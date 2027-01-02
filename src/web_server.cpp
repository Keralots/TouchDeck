// TouchDeck web portal, JSON APIs, live screen capture, OTA update, and
// captive-portal redirects. Static UI assets are streamed from PROGMEM in
// bounded chunks so the full page is never assembled in heap.
#include "web_server.h"
#include "pin_lock.h"
#include "portal_auth.h"
#include "debug_anim.h"
#include "settings.h"
#include "wifi_manager.h"
#include "display_ui.h"
#include "pc_metrics.h"
#include "device_metrics.h"
#include "led.h"
#include "haptic.h"
#include "deck_tof.h"
#include "deck_ths.h"
#include "encoder.h"
#include "audio.h"
#include "audio_say.h"
#include "agent.h"
#include "agent_audio.h"
#include "config.h"
#include "web_assets.h"
#include "deck_ui.h"
#include "lang/lang.h"
#include "deck_printers.h"
#include "deck_bambu_ha.h"
#include "deck_config.h"
#include "deck_ha.h"
#include <HTTPClient.h>
#include "deck_http.h"
#include "deck_mqtt.h"
#include "deck_weather.h"
#include "deck_icons.h"
#include "deck_tweenicons.h"
#include "deck_art.h"
#include "deck_wall.h"
#include "deck_photo.h"
#include "deck_panel.h"
#include "deck_daily.h"
#include "deck_sys.h"
#include "psram_json.h"
#include "crash_log.h"
#include "coproc_update.h"
#include "fw_update.h"
#include <LittleFS.h>
#include "web_pool.h"
#include <ArduinoJson.h>
#include <Update.h>
#include <esp_task_wdt.h>
#include <lwip/sockets.h>
#include <esp_heap_caps.h>
#include "esp_ota_ops.h"
#include <WiFi.h>
#include <string.h>
#include <time.h>
#include <algorithm>
#include <atomic>

static PooledWebServer server(80);

// Deferred restart (so the HTTP response flushes before reboot).
static unsigned long restartAt = 0;
static bool eraseWifiAtRestart = false;
static void scheduleRestart(unsigned long delayMs, bool eraseWifi = false) {
  restartAt = millis() + delayMs;
  eraseWifiAtRestart = eraseWifi;
}

// OTA state.
static bool   otaInProgress = false;
static bool   otaFirstChunk = true;
static String otaError = "";


// ---------------------------------------------------------------------------
//  Portal assets and JSON helpers
// ---------------------------------------------------------------------------
static bool writeClientAll(WiFiClient& client, const uint8_t* data, size_t len) {
  unsigned long lastProgress = millis();
  while (len > 0 && client.connected()) {
    size_t sent = client.write(data, len);
    if (sent > 0) {
      data += sent;
      len -= sent;
      lastProgress = millis();
    } else {
      if (millis() - lastProgress > 4000) return false;
      delay(1);
    }
  }
  return len == 0;
}

static void streamAsset(const void* data, size_t len, const char* contentType,
                        const char* cacheControl, bool gzipped = false) {
  static const size_t CHUNK_SIZE = 2048;
  uint8_t* chunk = (uint8_t*)malloc(CHUNK_SIZE);
  if (!chunk) {
    server.send(503, "text/plain", "Out of memory");
    return;
  }

  server.sendHeader("Cache-Control", cacheControl);
  if (gzipped) server.sendHeader("Content-Encoding", "gzip");
  server.setContentLength(len);
  server.send(200, contentType, "");
  WiFiClient client = server.client();

  bool ok = true;
  for (size_t offset = 0; offset < len && ok; offset += CHUNK_SIZE) {
    size_t count = min(CHUNK_SIZE, len - offset);
    memcpy_P(chunk, (const uint8_t*)data + offset, count);
    ok = writeClientAll(client, chunk, count);
    esp_task_wdt_reset();   // large asset + slow client can outlast the WDT
    delay(0);
  }
  free(chunk);
  if (!ok) client.stop();
}

static void handleRoot() {
  if (!portalAuthOk()) {
    streamAsset(WEB_LOGIN_HTML, sizeof(WEB_LOGIN_HTML), "text/html",
                "no-cache, no-store, must-revalidate", true);
    return;
  }
  streamAsset(WEB_INDEX_HTML, sizeof(WEB_INDEX_HTML), "text/html",
              "no-cache, no-store, must-revalidate", true);
}

static void handlePortalCss() {
  streamAsset(WEB_PORTAL_CSS, sizeof(WEB_PORTAL_CSS), "text/css",
              "public, max-age=31536000, immutable", true);
}

static void handlePortalJs() {
  streamAsset(WEB_PORTAL_JS, sizeof(WEB_PORTAL_JS), "application/javascript",
              "public, max-age=31536000, immutable", true);
}

static void sendJson(JsonVariantConst doc, int status = 200) {
  String out;
  serializeJson(doc, out);
  server.send(status, "application/json", out);
}

static void sendJsonMessage(int status, bool ok, const char* message,
                            bool restarting = false) {
  JsonDocument doc;
  doc["success"] = ok;
  doc["message"] = message;
  if (restarting) doc["restarting"] = true;
  sendJson(doc, status);
}

static void printerSettingsJson(JsonObject o);

static long clampedArg(const char* name, long current, long minValue, long maxValue) {
  if (!server.hasArg(name)) return current;
  long value = server.arg(name).toInt();
  if (value < minValue) value = minValue;
  if (value > maxValue) value = maxValue;
  return value;
}

static void formatMinuteOfDay(uint16_t minute, char* out, size_t outSize) {
  minute %= 1440;
  snprintf(out, outSize, "%02u:%02u", minute / 60, minute % 60);
}

static uint16_t minuteOfDayArg(const char* name, uint16_t current) {
  if (!server.hasArg(name)) return current;
  int hour = -1, minute = -1;
  if (sscanf(server.arg(name).c_str(), "%d:%d", &hour, &minute) != 2)
    return current;
  if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return current;
  return (uint16_t)(hour * 60 + minute);
}

static void presenceJson(JsonObject out) {
  out["sleep"] = presenceSettings.sleepMin;
  out["dim"] = presenceSettings.dimPct;
  if (presenceSettings.nightDimPct <= 100) out["nightDim"] = presenceSettings.nightDimPct;
  out["frame"] = presenceSettings.frame;
  out["frameEvery"] = presenceSettings.frameEvery;
  out["frameClock"] = presenceSettings.frameClock;
  out["frameCorner"] = presenceSettings.frameCorner;
  out["frameLarge"] = presenceSettings.frameLarge;
  out["frameWeather"] = presenceSettings.frameWeather;
  out["frameAnim"] = presenceSettings.frameAnim;
  out["frameSource"] = presenceSettings.frameSource;
  out["page"] = presenceSettings.page;
  out["pageId"] = presenceSettings.pageId;
  out["wakePage"] = presenceSettings.wakePage;
  out["pc"] = presenceSettings.pc;
  out["printing"] = presenceSettings.printing;
  out["nightWake"] = presenceSettings.nightWake;
  out["nightWakeLevel"] = presenceSettings.nightWakeLevel;
  JsonArray ids = out["entities"].to<JsonArray>();
  for (const String& id : presenceSettings.entities)
    if (id.length()) ids.add(id);
}

// Speaker settings, in /api/config and the backup.
static void audioSettingsJson(JsonObject o) {
  o["enabled"] = audioSettings.enabled;
  o["volume"] = audioSettings.volume;
  o["volumeScale"] = "db";  // backups without it hold the old linear volume
  o["nightMute"] = audioSettings.nightMute;
  o["click"] = audioSettings.click;
  o["finished"] = audioSettings.finished;
  o["error"] = audioSettings.error;
  o["cooled"] = audioSettings.cooled;
  o["timer"] = audioSettings.timer;
  o["wakeMs"] = audioSettings.wakeMs;
  o["keepOnMs"] = audioSettings.keepOnMs;
  o["fileFinished"] = audioSettings.fileFinished;
  o["fileError"] = audioSettings.fileError;
  o["fileCooled"] = audioSettings.fileCooled;
  o["fileTimer"] = audioSettings.fileTimer;
}

// An HA entity id as typed into the portal: domain.object, lowercase letters, digits, '_'.
static bool validEntityId(const String& id) {
  const int dot = id.indexOf('.');
  if (id.length() > 80 || dot <= 0 || dot == (int)id.length() - 1 || id.indexOf('.', dot + 1) >= 0) return false;
  for (size_t i = 0; i < id.length(); i++) {
    const char c = id[i];
    if (c != '.' && c != '_' && !isDigit(c) && !(c >= 'a' && c <= 'z')) return false;
  }
  return true;
}

static void encoderSettingsJson(JsonObject out, bool includePins) {
#if BOARD_HAS_ENCODER
  out["supported"] = true;
  JsonObject popup = out["popup"].to<JsonObject>();
  const EncoderPopupSettings& p = encoderPopupSettings;
  popup["style"] = p.style;
  popup["size"] = p.size;
  popup["opacity"] = p.opacity;
  popup["speed"] = p.speed;
  popup["holdMs"] = p.holdMs;
  popup["anim"] = p.anim;
  popup["entityColor"] = p.entityColor;
  popup["accentColor"] = p.accentColor;
  if (includePins) {
    JsonArray pins = out["allowedPins"].to<JsonArray>();
    for (uint8_t pin = 1; pin <= GPIO_PIN_MAX; pin++)
      if (ledPinAllowed(pin)) pins.add(pin);
  }
  JsonArray items = out["items"].to<JsonArray>();
  for (const EncoderSettings& s : encoderSettings) {
    JsonObject item = items.add<JsonObject>();
    item["enabled"] = s.enabled;
    item["pinA"] = s.pinA;
    item["pinB"] = s.pinB;
    item["pinKey"] = s.pinKey;
    item["reverse"] = s.reverse;
    item["mode"] = s.mode;
    item["stepPct"] = s.stepPct;
    item["countsPerDetent"] = s.countsPerDetent;
    item["popupY"] = s.popupY;
    item["edge"] = s.edge;
    item["entity"] = s.entity;
  }
#else
  out["supported"] = false;
  out["items"].to<JsonArray>();
  if (includePins) out["allowedPins"].to<JsonArray>();
#endif
}

#if BOARD_HAS_ENCODER
static bool validateEncoders(const EncoderSettings* items, const LedSettings& led,
                             const HapticSettings& haptic, bool sdCard) {
  for (size_t i = 0; i < ENCODER_COUNT; i++) {
    const EncoderSettings& s = items[i];
    String error = encoderPinError(items, i, led, haptic, sdCard);
    const String entity(s.entity);
    if (!error.length() && s.mode == ENCODER_FIXED && (s.enabled || entity.length()) &&
        (!encoderHaEntity(s.entity) || !validEntityId(entity)))
      error = "needs a valid light, media_player or climate entity ID for fixed mode.";
    if (!error.length() && s.countsPerDetent != 2 && s.countsPerDetent != 4)
      error = "needs 2 or 4 counts per detent.";
    if (error.length()) {
      sendJsonMessage(400, false, (String("Encoder ") + (i + 1) + " " + error).c_str());
      return false;
    }
  }
  return true;
}
#endif

// The token never leaves the deck: the portal and backups only learn whether one is set.
static void agentSettingsJson(JsonObject o) {
  o["mic"] = agentHasMic();
  o["enabled"] = agentSettings.enabled;
  o["backend"] = agentSettings.backend == AGENT_BACKEND_HA ? "ha" : "xiaozhi";
  o["pipeline"] = agentSettings.pipeline;
  o["url"] = agentSettings.url;
  o["tokenSet"] = agentSettings.token[0] != 0;
  o["pga"] = agentSettings.pga;
  o["boost"] = agentSettings.boostDb;
  o["endPauseMs"] = agentSettings.endPauseMs;
  o["idleSec"] = agentSettings.idleSec;
  o["chimes"] = agentSettings.chimes;
}

static const char* quickPanelName(QuickPanelMode m) {
  return m == QP_PIN ? "pin" : m == QP_OFF ? "off" : "open";
}

static bool quickPanelParse(const char* text, QuickPanelMode& out) {
  if (!strcmp(text, "open")) out = QP_OPEN;
  else if (!strcmp(text, "pin")) out = QP_PIN;
  else if (!strcmp(text, "off")) out = QP_OFF;
  else return false;
  return true;
}

// Settings sections shared by /api/config and the backup export, in the same key order.
static void displaySettingsJson(JsonObject display) {
  display["rotation"] = dispSettings.rotation;
  display["brightness"] = brightness;
  display["tempScale"] = dispSettings.tempScaleMax;
  display["powerScale"] = dispSettings.powerScaleW;
  display["warnThreshold"] = dispSettings.warnThresholdPct;
  display["theme"] = dispSettings.theme;
  display["glassTint"] = dispSettings.glassTint;
  display["glassBlur"] = dispSettings.glassBlur;
  display["glassDim"] = dispSettings.glassDim;
  display["glassEdge"] = dispSettings.glassEdge;
  display["glassBend"] = dispSettings.glassBend;
  display["wallEvery"] = dispSettings.wallEvery;
  display["wallOrder"] = dispSettings.wallOrder;
  display["wallDaily"] = wallSourceDaily(dispSettings.wallSource);
  display["wallSource"] = dispSettings.wallSource;
  display["wallFollow"] = dispSettings.wallFollow;
  display["nightWall"] = dispSettings.nightWall;
  display["nightBy"] = dispSettings.nightBy;
  display["nightFromMinute"] = dispSettings.nightFromMin;
  display["nightToMinute"] = dispSettings.nightToMin;
  display["sdCard"] = dispSettings.sdCard;
  display["dailyMax"] = dispSettings.dailyMax;
  display["dailyHour"] = dispSettings.dailyHour;
  display["dailyOrient"] = dispSettings.dailyOrient;
  display["dailyCount"] = dispSettings.dailyCount;
  display["glassOn"] = dispSettings.glassOn;
  display["glassAutoText"] = dispSettings.glassAutoText;
  display["smoothCharts"] = dispSettings.smoothCharts;
  display["printerFx"] = dispSettings.printerFx;
  display["tileFx"] = dispSettings.tileFx;
  display["fxTouch"] = dispSettings.fxTouch;
  display["fxToggle"] = dispSettings.fxToggle;
  display["fxPage"] = dispSettings.fxPage;
  display["fxCard"] = dispSettings.fxCard;
}

static void advancedSettingsJson(JsonObject adv) {
  adv["printers"] = advSettings.printers;
  adv["featHa"] = advSettings.featHa;
  adv["featPc"] = advSettings.featPc;
  adv["featAgent"] = advSettings.featAgent;
  adv["weather60"] = advSettings.weather60;
  adv["charts60"] = advSettings.charts60;
  adv["clock60"] = advSettings.clock60;
  adv["smoothDisplay"] = advSettings.smoothDisplay;
}

// withPins: the portal also gets the pins an encoder may use.
static void hardwareSettingsJson(JsonDocument& doc, bool withPins) {
  JsonObject haptic = doc["haptic"].to<JsonObject>();
  haptic["enabled"] = hapticSettings.enabled;
  haptic["pin"] = hapticSettings.pin;
  haptic["strength"] = hapticSettings.strength;
  haptic["pulseMs"] = hapticSettings.pulseMs;
  JsonObject tof = doc["tof"].to<JsonObject>();
  tof["enabled"] = tofSettings.enabled;
  tof["sdaPin"] = tofSettings.sdaPin;
  tof["sclPin"] = tofSettings.sclPin;
  JsonObject tempHum = doc["tempHum"].to<JsonObject>();
  tempHum["enabled"] = tempHumSettings.enabled;
  tempHum["pin"] = tempHumSettings.pin;
  tempHum["model"] = tempHumSettings.model;
  encoderSettingsJson(doc["encoders"].to<JsonObject>(), withPins);
  audioSettingsJson(doc["audio"].to<JsonObject>());
  agentSettingsJson(doc["agent"].to<JsonObject>());
}

// withSsid: only the portal shows the WiFi name; the export leaves it out.
static void networkSettingsJson(JsonDocument& doc, bool withSsid) {
  JsonObject clock = doc["clock"].to<JsonObject>();
  clock["use24h"] = netSettings.use24h;
  clock["timezone"] = netSettings.timezoneStr;
  clock["source"] = timeSource == TIME_SRC_HA ? "ha" : "ntp";

  JsonObject network = doc["network"].to<JsonObject>();
  if (withSsid) network["ssid"] = wifiSSID;
  network["hostname"] = netSettings.hostname;
  network["mdns"] = netSettings.mdnsEnabled;
  network["showIp"] = netSettings.showIPAtStartup;
  network["dhcp"] = netSettings.useDHCP;
  network["staticIp"] = netSettings.staticIP;
  network["gateway"] = netSettings.gateway;
  network["subnet"] = netSettings.subnet;
  network["dns"] = netSettings.dns;
}

static void handleApiConfig() {
  JsonDocument doc(psramJson());
  doc["product"] = PRODUCT_NAME;
  doc["version"] = FW_VERSION;
  doc["board"] = BOARD_VARIANT;
  doc["ip"] = WiFi.localIP().toString();
  doc["deck"] = true;
  doc["setup"] = setupPending() && !isAPMode();
  doc["security"]["pin"] = pinIsSet();
  const EditLock edit = pinEditLock();
  doc["security"]["edit"] = edit == EDIT_ALLOWED ? "allow" : edit == EDIT_OFF ? "off" : "ask";
  doc["security"]["relock"] = pinRelockEach() ? "each" : "idle";
  // Screen and grid facts for the portal's page editor and picture uploads.
  JsonObject screen = doc["screen"].to<JsonObject>();
  screen["w"] = deck::screenW(false);
  screen["h"] = deck::screenH(false);
  screen["gridMax"] = deck::GRID_MAX;
  screen["maxTiles"] = deck::MAX_PAGE_TILES;
  screen["maxJpeg"] = (uint32_t)deck::WALL_MAX_JPEG;
  JsonObject grid = screen["grid"].to<JsonObject>();
  grid["landscape"][0] = BOARD_GRID_LANDSCAPE_COLS;
  grid["landscape"][1] = BOARD_GRID_LANDSCAPE_ROWS;
  grid["portrait"][0] = BOARD_GRID_PORTRAIT_COLS;
  grid["portrait"][1] = BOARD_GRID_PORTRAIT_ROWS;
  JsonObject pick = screen["pick"].to<JsonObject>();
  pick["landscape"][0] = BOARD_GRID_PICK_LANDSCAPE_COLS;
  pick["landscape"][1] = BOARD_GRID_PICK_LANDSCAPE_ROWS;
  pick["portrait"][0] = BOARD_GRID_PICK_PORTRAIT_COLS;
  pick["portrait"][1] = BOARD_GRID_PICK_PORTRAIT_ROWS;

  displaySettingsJson(doc["display"].to<JsonObject>());

  JsonObject backlight = doc["backlight"].to<JsonObject>();
  backlight["nightEnabled"] = backlightSettings.nightEnabled != 0;
  backlight["nightBrightness"] = backlightSettings.nightBrightness;
  char timeBuf[6];
  formatMinuteOfDay(backlightSettings.nightStartMinute, timeBuf, sizeof(timeBuf));
  backlight["nightStart"] = timeBuf;
  formatMinuteOfDay(backlightSettings.nightEndMinute, timeBuf, sizeof(timeBuf));
  backlight["nightEnd"] = timeBuf;

  JsonObject led = doc["led"].to<JsonObject>();
  led["enabled"] = ledSettings.enabled != 0;
  led["pin"] = ledSettings.pin;
  led["pinValid"] = ledPinValid();
  led["brightness"] = ledSettings.brightness;
  led["nightEnabled"] = ledSettings.nightEnabled != 0;
  led["nightBrightness"] = ledSettings.nightBrightness;
  formatMinuteOfDay(ledSettings.nightStartMinute, timeBuf, sizeof(timeBuf));
  led["nightStart"] = timeBuf;
  formatMinuteOfDay(ledSettings.nightEndMinute, timeBuf, sizeof(timeBuf));
  led["nightEnd"] = timeBuf;
  led["followDisplay"] = ledSettings.followDisplay != 0;
  led["offlineOff"] = ledSettings.offlineOff != 0;
  led["entity"] = deckLedEntity();
  advancedSettingsJson(doc["advanced"].to<JsonObject>());
  doc["advanced"]["smoothDisplayOption"] = deck::panelScanRingOption();
  doc["advanced"]["header"] = deckHeaderVisible();
  doc["advanced"]["dots"] = deckPageDotsVisible();
  doc["advanced"]["cardIds"] = deckCardIdsVisible();
  doc["advanced"]["swipe"] = deckPageSwipe();
  doc["advanced"]["quickPanel"] = quickPanelName(deckQuickPanel());
  doc["advanced"]["homeAfterS"] = deckHomeAfter();
  doc["advanced"]["notifyLook"] = deckNotifyLook() == NOTIFY_FULL ? "full" : "banner";
  doc["advanced"]["language"] = langCode();
  JsonArray langs = doc["advanced"]["languages"].to<JsonArray>();
  for (size_t i = 0; i < langCount(); i++) {
    JsonObject l = langs.add<JsonObject>();
    l["code"] = langAt(i).code;
    l["name"] = langAt(i).name;
  }
  doc["advanced"]["fps60"] = deckRefreshClock();
  printerSettingsJson(doc["printers"].to<JsonObject>());
  mqttConfigJson(doc["mqtt"].to<JsonObject>(), true);
  presenceJson(doc["presence"].to<JsonObject>());
  JsonArray ledPins = led["allowedPins"].to<JsonArray>();
  for (uint8_t pin = 0; pin <= GPIO_PIN_MAX; pin++) {
    if (ledPinAllowed(pin)) ledPins.add(pin);
  }
  hardwareSettingsJson(doc, true);

  networkSettingsJson(doc, true);

  // "metrics": the default PC's (older portals), "pcs": every known PC.
  JsonArray metrics = doc["metrics"].to<JsonArray>();
  JsonArray pcs = doc["pcs"].to<JsonArray>();
  for (int p = 0; p < MAX_PCS; p++) {
    const PcSource& src = pcSources[p];
    if (!src.used) continue;
    JsonObject pc = pcs.add<JsonObject>();
    pc["id"] = src.id;
    pc["name"] = src.name;
    pc["online"] = src.data.online;
    pc["paired"] = src.paired;
    pc["control"] = src.data.online && src.cmdPort != 0;
    if (src.data.online) pc["ip"] = IPAddress(src.ip).toString();
    JsonArray list = pc["metrics"].to<JsonArray>();
    for (uint8_t i = 0; i < src.data.count; i++) {
      const PcMetric& m = src.data.metrics[i];
      for (JsonArray a : {list, p == 0 ? metrics : JsonArray()}) {
        if (a.isNull()) continue;
        JsonObject metric = a.add<JsonObject>();
        metric["id"] = m.id;
        metric["name"] = m.name;
        metric["value"] = m.value;
        metric["unit"] = m.unit;
      }
    }
  }
  // The deck's own readings, for metric tiles with "pc": "@deck".
  if (const PcSource* dev = deviceSource()) {
    JsonArray list = doc["deckMetrics"].to<JsonArray>();
    for (uint8_t i = 0; i < dev->data.count; i++) {
      const PcMetric& m = dev->data.metrics[i];
      JsonObject metric = list.add<JsonObject>();
      metric["id"] = m.id;
      metric["name"] = m.name;
      if (isfinite(m.value)) metric["value"] = m.value;
      metric["unit"] = m.unit;
    }
  }

  sendJson(doc);
}

// ---------------------------------------------------------------------------
//  Portable configuration backup
//
//  WiFi credentials and the Home Assistant token are never included, so a
//  backup can be shared, and a restore never disconnects the device.
// ---------------------------------------------------------------------------
static const char* CONFIG_BACKUP_FORMAT = "touchdeck-config";
static const uint8_t CONFIG_BACKUP_SCHEMA = 1;
// The deck layout rides along, so this is far more than the settings alone.
static const size_t CONFIG_IMPORT_MAX_BYTES = 96 * 1024;

static void handleConfigExport() {
  JsonDocument doc(psramJson());
  doc["format"] = CONFIG_BACKUP_FORMAT;
  doc["schema"] = CONFIG_BACKUP_SCHEMA;
  doc["product"] = PRODUCT_NAME;
  doc["firmware"] = FW_VERSION;
  doc["board"] = BOARD_VARIANT;
  doc["wifiCredentialsIncluded"] = false;

  displaySettingsJson(doc["display"].to<JsonObject>());

  JsonObject backlight = doc["backlight"].to<JsonObject>();
  backlight["nightEnabled"] = backlightSettings.nightEnabled != 0;
  backlight["nightBrightness"] = backlightSettings.nightBrightness;
  backlight["nightStartMinute"] = backlightSettings.nightStartMinute;
  backlight["nightEndMinute"] = backlightSettings.nightEndMinute;

  JsonObject led = doc["led"].to<JsonObject>();
  led["enabled"] = ledSettings.enabled != 0;
  led["pin"] = ledSettings.pin;
  led["brightness"] = ledSettings.brightness;
  led["nightEnabled"] = ledSettings.nightEnabled != 0;
  led["nightBrightness"] = ledSettings.nightBrightness;
  led["nightStartMinute"] = ledSettings.nightStartMinute;
  led["nightEndMinute"] = ledSettings.nightEndMinute;
  led["followDisplay"] = ledSettings.followDisplay != 0;
  led["offlineOff"] = ledSettings.offlineOff != 0;
  hardwareSettingsJson(doc, false);
  advancedSettingsJson(doc["advanced"].to<JsonObject>());
  printerSettingsJson(doc["printers"].to<JsonObject>());
  mqttConfigJson(doc["mqtt"].to<JsonObject>(), false);
  presenceJson(doc["presence"].to<JsonObject>());

  networkSettingsJson(doc, false);

  String out;
  serializeJson(doc, out);
  // deckConfigText() returns validated JSON, so splice it in as text: a parsed
  // copy of a large deck emptied the internal heap and WiFi aborted.
  String deckText;
  deck::deckConfigText(deckText);
  out.remove(out.length() - 1);
  out.reserve(out.length() + deckText.length() + 48);
  out += ",\"deck\":{\"header\":";
  out += deckHeaderVisible() ? "true" : "false";
  out += ",\"dots\":";
  out += deckPageDotsVisible() ? "true" : "false";
  out += ",\"cardIds\":";
  out += deckCardIdsVisible() ? "true" : "false";
  out += ",\"swipe\":";
  out += deckPageSwipe() ? "true" : "false";
  out += ",\"quickPanel\":\"";
  out += quickPanelName(deckQuickPanel());
  out += "\",\"homeAfterS\":";
  out += deckHomeAfter();
  out += ",\"notifyLook\":\"";
  out += deckNotifyLook() == NOTIFY_FULL ? "full" : "banner";
  out += "\",\"language\":\"";
  out += langCode();
  out += "\",\"config\":";
  out += deckText;
  out += "}}";
  server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
  server.sendHeader("Content-Disposition",
                    "attachment; filename=touchdeck-config.json");
  server.send(200, "application/json", out);
}

static bool validIp(const String& value, bool allowEmpty = false) {
  if (allowEmpty && value.length() == 0) return true;
  IPAddress parsed;
  return parsed.fromString(value);
}

static bool backupFieldError(String& error, const char* path,
                             const char* expectation) {
  error = "Invalid backup field '";
  error += path;
  error += "': ";
  error += expectation;
  return false;
}

static bool readBackupInteger(JsonObjectConst object, const char* key,
                              long minValue, long maxValue, long& out,
                              String& error, const char* path) {
  JsonVariantConst value = object[key];
  if (value.isNull() || !value.is<long>())
    return backupFieldError(error, path, "expected an integer");
  const long parsed = value.as<long>();
  if (parsed < minValue || parsed > maxValue)
    return backupFieldError(error, path, "value is out of range");
  out = parsed;
  return true;
}

static bool readBackupBool(JsonObjectConst object, const char* key, bool& out,
                           String& error, const char* path) {
  JsonVariantConst value = object[key];
  if (value.isNull() || !value.is<bool>())
    return backupFieldError(error, path, "expected true or false");
  out = value.as<bool>();
  return true;
}

static bool readBackupString(JsonObjectConst object, const char* key,
                             size_t maxLength, const char*& out,
                             String& error, const char* path) {
  JsonVariantConst value = object[key];
  if (value.isNull() || !value.is<const char*>())
    return backupFieldError(error, path, "expected text");
  out = value.as<const char*>();
  if (!out || strlen(out) > maxLength)
    return backupFieldError(error, path, "text is too long");
  return true;
}

// Printers page settings, in /api/config and the backup.
static void printerSettingsJson(JsonObject o) {
  o["errors"] = printerSettings.errors;
  o["errorsAll"] = printerSettings.errorsAll;
  o["errorWake"] = printerSettings.errorWake;
  o["follow"] = printerSettings.follow;
  o["followTurn"] = printerSettings.followTurnS;
  o["followBack"] = printerSettings.followBackMin;
  o["coolAlert"] = printerSettings.coolAlert;
  o["coolTemp"] = printerSettings.coolTemp;
  o["kwhPrice"] = printerSettings.kwhPrice;
  o["currency"] = printerSettings.currency;
}

// Price per kWh: "0.85" or "0,85", 0..100, empty = 0; false when malformed.
static bool parsePrice(String v, float& out) {
  v.trim();
  v.replace(",", ".");
  if (!v.length()) {
    out = 0;
    return true;
  }
  char* end = nullptr;
  const float f = strtof(v.c_str(), &end);
  if (!end || *end || !isfinite(f) || f < 0 || f > 100) return false;
  out = f;
  return true;
}

static void handleConfigImport() {
  const String& body = server.arg("plain");
  if (body.length() == 0) {
    sendJsonMessage(400, false, "Choose a TouchDeck backup file.");
    return;
  }
  if (body.length() > CONFIG_IMPORT_MAX_BYTES) {
    sendJsonMessage(413, false, "The configuration backup is too large.");
    return;
  }

  JsonDocument doc(psramJson());
  if (deserializeJson(doc, body)) {
    sendJsonMessage(400, false, "The selected file is not valid JSON.");
    return;
  }
  JsonObjectConst root = doc.as<JsonObjectConst>();
  if (root.isNull()) {
    sendJsonMessage(400, false, "The backup root must be a JSON object.");
    return;
  }

  const char* format = nullptr;
  String error;
  if (!readBackupString(root, "format", 40, format, error, "format") ||
      strcmp(format, CONFIG_BACKUP_FORMAT) != 0) {
    sendJsonMessage(400, false, "This is not a TouchDeck configuration backup.");
    return;
  }
  long integer = 0;
  if (!readBackupInteger(root, "schema", 1, CONFIG_BACKUP_SCHEMA, integer, error, "schema")) {
    sendJsonMessage(400, false, "This backup schema is not supported by this firmware.");
    return;
  }

  JsonObjectConst display = root["display"].as<JsonObjectConst>();
  JsonObjectConst backlight = root["backlight"].as<JsonObjectConst>();
  JsonObjectConst led = root["led"].as<JsonObjectConst>();
  JsonObjectConst clock = root["clock"].as<JsonObjectConst>();
  JsonObjectConst network = root["network"].as<JsonObjectConst>();
  JsonObjectConst deckIn = root["deck"].as<JsonObjectConst>();
  if (display.isNull() || backlight.isNull() || led.isNull() || clock.isNull() ||
      network.isNull() || deckIn.isNull()) {
    sendJsonMessage(400, false, "The backup is incomplete.");
    return;
  }

  // A backup that leaves a display field out (older firmware) restores its default.
  DisplaySettings nextDisplay;
  defaultDisplaySettings(nextDisplay);
  NetworkSettings nextNetwork = netSettings;
  BacklightSettings nextBacklight = backlightSettings;
  LedSettings nextLed = ledSettings;
  uint8_t nextBrightness = brightness;
  bool nextHeader = deckHeaderVisible();
  bool flag = false;

#define READ_INT(section, key, minValue, maxValue, target, castType) \
  do { \
    if (!readBackupInteger(section, key, minValue, maxValue, integer, error, \
                           #section "." key)) { \
      sendJsonMessage(400, false, error.c_str()); \
      return; \
    } \
    target = (castType)integer; \
  } while (0)
#define READ_BOOL(section, key, target) \
  do { \
    if (!readBackupBool(section, key, flag, error, #section "." key)) { \
      sendJsonMessage(400, false, error.c_str()); \
      return; \
    } \
    target = flag; \
  } while (0)

  READ_INT(display, "rotation", 0, 3, nextDisplay.rotation, uint8_t);
  READ_INT(display, "brightness", 0, 255, nextBrightness, uint8_t);
  READ_INT(display, "tempScale", 1, 500, nextDisplay.tempScaleMax, uint16_t);
  READ_INT(display, "powerScale", 1, 65535, nextDisplay.powerScaleW, uint16_t);
  READ_INT(display, "warnThreshold", 0, 100, nextDisplay.warnThresholdPct, uint8_t);
  READ_INT(display, "theme", 0, 2, nextDisplay.theme, uint8_t);
  if (!display["glassTint"].isNull()) READ_INT(display, "glassTint", 0, 90, nextDisplay.glassTint, uint8_t);
  if (!display["glassBlur"].isNull()) READ_INT(display, "glassBlur", 0, 24, nextDisplay.glassBlur, uint8_t);
  if (!display["glassDim"].isNull()) READ_INT(display, "glassDim", 0, 60, nextDisplay.glassDim, uint8_t);
  if (!display["glassEdge"].isNull()) READ_INT(display, "glassEdge", 0, 1, nextDisplay.glassEdge, uint8_t);
  if (!display["glassBend"].isNull()) READ_INT(display, "glassBend", 0, 44, nextDisplay.glassBend, uint8_t);
  if (!display["wallEvery"].isNull()) READ_INT(display, "wallEvery", 0, 60, nextDisplay.wallEvery, uint8_t);
  if (!display["wallOrder"].isNull()) READ_INT(display, "wallOrder", 0, 1, nextDisplay.wallOrder, uint8_t);
  if (!display["wallSource"].isNull()) {
    READ_INT(display, "wallSource", 0, 3, nextDisplay.wallSource, uint8_t);
  } else if (!display["wallDaily"].isNull()) {
    READ_BOOL(display, "wallDaily", nextDisplay.wallDaily);
    nextDisplay.wallSource = nextDisplay.wallDaily ? 1 : 0;
  }
  nextDisplay.wallDaily = wallSourceDaily(nextDisplay.wallSource);
  if (!display["wallFollow"].isNull()) READ_BOOL(display, "wallFollow", nextDisplay.wallFollow);
  if (!display["nightWall"].isNull()) READ_INT(display, "nightWall", 0, 6, nextDisplay.nightWall, uint8_t);
  if (!display["nightBy"].isNull()) READ_INT(display, "nightBy", 0, 1, nextDisplay.nightBy, uint8_t);
  if (!display["nightFromMinute"].isNull())
    READ_INT(display, "nightFromMinute", 0, 1439, nextDisplay.nightFromMin, uint16_t);
  if (!display["nightToMinute"].isNull()) READ_INT(display, "nightToMinute", 0, 1439, nextDisplay.nightToMin, uint16_t);
  if (!display["sdCard"].isNull()) READ_BOOL(display, "sdCard", nextDisplay.sdCard);
  if (!display["dailyMax"].isNull()) READ_INT(display, "dailyMax", 50, 500, nextDisplay.dailyMax, uint16_t);
  if (!validDailyMax(nextDisplay.dailyMax)) {
    sendJsonMessage(400, false, "invalid dailyMax");
    return;
  }
  if (!display["dailyHour"].isNull()) READ_INT(display, "dailyHour", 0, 23, nextDisplay.dailyHour, uint8_t);
  if (!display["dailyOrient"].isNull()) READ_INT(display, "dailyOrient", 0, 2, nextDisplay.dailyOrient, uint8_t);
  if (!display["dailyCount"].isNull())
    READ_INT(display, "dailyCount", 1, DAILY_MAX_COUNT, nextDisplay.dailyCount, uint8_t);
  if (!validWallEvery(nextDisplay.wallEvery)) {
    sendJsonMessage(400, false, "invalid wallEvery");
    return;
  }
  if (!display["glassOn"].isNull()) READ_INT(display, "glassOn", 20, 100, nextDisplay.glassOn, uint8_t);
  if (!display["glassAutoText"].isNull()) READ_BOOL(display, "glassAutoText", nextDisplay.glassAutoText);
  if (!display["smoothCharts"].isNull()) READ_BOOL(display, "smoothCharts", nextDisplay.smoothCharts);
  if (!display["printerFx"].isNull()) READ_BOOL(display, "printerFx", nextDisplay.printerFx);
  if (!display["tileFx"].isNull()) READ_INT(display, "tileFx", 0, 5, nextDisplay.tileFx, uint8_t);
  if (!display["fxTouch"].isNull()) READ_INT(display, "fxTouch", 0, 4, nextDisplay.fxTouch, uint8_t);
  if (!display["fxToggle"].isNull()) READ_INT(display, "fxToggle", 0, 5, nextDisplay.fxToggle, uint8_t);
  if (!display["fxPage"].isNull()) READ_INT(display, "fxPage", 0, 5, nextDisplay.fxPage, uint8_t);
  if (!display["fxCard"].isNull()) READ_INT(display, "fxCard", 0, 3, nextDisplay.fxCard, uint8_t);

  READ_BOOL(backlight, "nightEnabled", nextBacklight.nightEnabled);
  READ_INT(backlight, "nightBrightness", 0, 255, nextBacklight.nightBrightness, uint8_t);
  READ_INT(backlight, "nightStartMinute", 0, 1439, nextBacklight.nightStartMinute, uint16_t);
  READ_INT(backlight, "nightEndMinute", 0, 1439, nextBacklight.nightEndMinute, uint16_t);

  READ_BOOL(led, "enabled", nextLed.enabled);
  READ_INT(led, "pin", 0, GPIO_PIN_MAX, nextLed.pin, uint8_t);
  READ_INT(led, "brightness", 0, 255, nextLed.brightness, uint8_t);
  READ_BOOL(led, "nightEnabled", nextLed.nightEnabled);
  READ_INT(led, "nightBrightness", 0, 255, nextLed.nightBrightness, uint8_t);
  if (!led["nightStartMinute"].isNull()) {
    READ_INT(led, "nightStartMinute", 0, 1439, nextLed.nightStartMinute, uint16_t);
    READ_INT(led, "nightEndMinute", 0, 1439, nextLed.nightEndMinute, uint16_t);
  } else {
    // Older backup: the LED dimmed only inside the backlight's schedule.
    nextLed.nightStartMinute = nextBacklight.nightStartMinute;
    nextLed.nightEndMinute = nextBacklight.nightEndMinute;
    if (!nextBacklight.nightEnabled) nextLed.nightEnabled = 0;
  }
  READ_BOOL(led, "followDisplay", nextLed.followDisplay);
  READ_BOOL(led, "offlineOff", nextLed.offlineOff);
  if (nextLed.enabled && !ledPinAllowed(nextLed.pin, nextDisplay.sdCard)) {
    sendJsonMessage(400, false, "The backup uses an LED GPIO this board does not allow.");
    return;
  }

  HapticSettings nextHaptic;  // older backups: off
  JsonObjectConst haptic = root["haptic"].as<JsonObjectConst>();
  if (!haptic.isNull()) {
    READ_BOOL(haptic, "enabled", nextHaptic.enabled);
    READ_INT(haptic, "pin", 0, GPIO_PIN_MAX, nextHaptic.pin, uint8_t);
    READ_INT(haptic, "strength", HAPTIC_MIN_STRENGTH, 100, nextHaptic.strength, uint8_t);
    READ_INT(haptic, "pulseMs", HAPTIC_MIN_MS, HAPTIC_MAX_MS, nextHaptic.pulseMs, uint8_t);
    if (nextHaptic.enabled &&
        (!ledPinAllowed(nextHaptic.pin, nextDisplay.sdCard) ||
         (nextLed.enabled && nextLed.pin == nextHaptic.pin))) {
      sendJsonMessage(400, false, "The backup uses a vibration motor GPIO this board does not allow.");
      return;
    }
  }

  TofSettings nextTof;  // older backups: off, board-default pins
  JsonObjectConst tof = root["tof"].as<JsonObjectConst>();
  if (!tof.isNull()) {
    READ_BOOL(tof, "enabled", nextTof.enabled);
    READ_INT(tof, "sdaPin", 0, GPIO_PIN_MAX, nextTof.sdaPin, uint8_t);
    READ_INT(tof, "sclPin", 0, GPIO_PIN_MAX, nextTof.sclPin, uint8_t);
    if (nextTof.enabled &&
        (nextTof.sdaPin == 0 || nextTof.sclPin == 0 || nextTof.sdaPin == nextTof.sclPin ||
         !ledPinAllowed(nextTof.sdaPin, nextDisplay.sdCard) ||
         !ledPinAllowed(nextTof.sclPin, nextDisplay.sdCard) ||
         (nextLed.enabled && (nextLed.pin == nextTof.sdaPin || nextLed.pin == nextTof.sclPin)) ||
         (nextHaptic.enabled && (nextHaptic.pin == nextTof.sdaPin || nextHaptic.pin == nextTof.sclPin)))) {
      sendJsonMessage(400, false, "The backup uses ToF GPIOs this board does not allow.");
      return;
    }
  }

#if BOARD_HAS_ENCODER
  EncoderSettings nextEncoders[ENCODER_COUNT] = {defaultEncoderSettings(0), defaultEncoderSettings(1)};
  EncoderPopupSettings nextPopup;
  if (!root["encoders"].isNull()) {
    const JsonVariantConst popupValue = root["encoders"]["popup"];
    if (!popupValue.isNull()) {
      const JsonObjectConst popup = popupValue.as<JsonObjectConst>();
      READ_INT(popup, "style", ENCODER_POPUP_DROPLET, ENCODER_POPUP_CARD, nextPopup.style, uint8_t);
      READ_INT(popup, "size", 0, 2, nextPopup.size, uint8_t);
      READ_INT(popup, "opacity", 40, 100, nextPopup.opacity, uint8_t);
      READ_INT(popup, "speed", 50, 200, nextPopup.speed, uint8_t);
      READ_INT(popup, "holdMs", 800, 4000, nextPopup.holdMs, uint16_t);
      READ_INT(popup, "anim", ENCODER_POPUP_STYLE, ENCODER_POPUP_POP, nextPopup.anim, uint8_t);
      READ_BOOL(popup, "entityColor", nextPopup.entityColor);
      READ_INT(popup, "accentColor", 0, 0xFFFFFF, nextPopup.accentColor, uint32_t);
    }
    JsonArrayConst items = root["encoders"]["items"].as<JsonArrayConst>();
    if (items.isNull() || items.size() > ENCODER_COUNT) {
      sendJsonMessage(400, false, "Invalid encoder settings in the backup.");
      return;
    }
    size_t i = 0;
    for (JsonObjectConst item : items) {
      EncoderSettings& s = nextEncoders[i++];
      READ_BOOL(item, "enabled", s.enabled);
      READ_INT(item, "pinA", 0, GPIO_PIN_MAX, s.pinA, uint8_t);
      READ_INT(item, "pinB", 0, GPIO_PIN_MAX, s.pinB, uint8_t);
      READ_INT(item, "pinKey", 0, GPIO_PIN_MAX, s.pinKey, uint8_t);
      READ_BOOL(item, "reverse", s.reverse);
      READ_INT(item, "mode", ENCODER_FOLLOW, ENCODER_DECK, s.mode, uint8_t);
      READ_INT(item, "stepPct", 1, 25, s.stepPct, uint8_t);
      READ_INT(item, "countsPerDetent", 2, 4, s.countsPerDetent, uint8_t);
      READ_INT(item, "popupY", 5, 95, s.popupY, uint8_t);
      if (!item["edge"].isNull()) {
        READ_INT(item, "edge", 0, 1, s.edge, uint8_t);
      }
      const char* entity;
      if (!readBackupString(item, "entity", sizeof(s.entity) - 1, entity, error, "encoders.entity")) {
        sendJsonMessage(400, false, error.c_str());
        return;
      }
      strlcpy(s.entity, entity, sizeof(s.entity));
    }
  }
  if (!validateEncoders(nextEncoders, nextLed, nextHaptic, nextDisplay.sdCard)) return;
  if (nextTof.enabled)
    for (const EncoderSettings& enc : nextEncoders)
      for (uint8_t pin : {nextTof.sdaPin, nextTof.sclPin})
        if (enc.enabled && (enc.pinA == pin || enc.pinB == pin || enc.pinKey == pin)) {
          sendJsonMessage(400, false, "The backup gives an encoder and the ToF sensor the same GPIO.");
          return;
        }
#endif

  TempHumSettings nextTempHum;  // older backups: off, board-default pin
  JsonObjectConst tempHum = root["tempHum"].as<JsonObjectConst>();
  if (!tempHum.isNull()) {
    READ_BOOL(tempHum, "enabled", nextTempHum.enabled);
    READ_INT(tempHum, "pin", 0, GPIO_PIN_MAX, nextTempHum.pin, uint8_t);
    READ_INT(tempHum, "model", 0, 1, nextTempHum.model, uint8_t);
  }
  // Same conflict validation as the hardware form path.
  if (nextTempHum.enabled) {
    bool clash = nextTempHum.pin == 0 || !ledPinAllowed(nextTempHum.pin, nextDisplay.sdCard) ||
                 (nextLed.enabled && nextLed.pin == nextTempHum.pin) ||
                 (nextHaptic.enabled && nextHaptic.pin == nextTempHum.pin) ||
                 (nextTof.enabled && (nextTof.sdaPin == nextTempHum.pin || nextTof.sclPin == nextTempHum.pin));
#if BOARD_HAS_ENCODER
    for (const EncoderSettings& enc : nextEncoders) {
      if (!enc.enabled) continue;
      if (enc.pinA == nextTempHum.pin || enc.pinB == nextTempHum.pin || enc.pinKey == nextTempHum.pin) clash = true;
    }
#endif
    if (clash) {
      sendJsonMessage(400, false, "The backup uses a temperature/humidity GPIO this board does not allow.");
      return;
    }
  }

  READ_BOOL(clock, "use24h", nextNetwork.use24h);
  const char* textValue = nullptr;
  if (!readBackupString(clock, "timezone", sizeof(nextNetwork.timezoneStr) - 1,
                        textValue, error, "clock.timezone")) {
    sendJsonMessage(400, false, error.c_str());
    return;
  }
  strlcpy(nextNetwork.timezoneStr, textValue, sizeof(nextNetwork.timezoneStr));
  // Backups from before the time source: NTP.
  uint8_t nextTimeSource = TIME_SRC_NTP;
  if (!clock["source"].isNull()) {
    const char* src = clock["source"] | "";
    if (strcmp(src, "ntp") && strcmp(src, "ha")) {
      sendJsonMessage(400, false, "clock.source: expected \"ntp\" or \"ha\"");
      return;
    }
    nextTimeSource = !strcmp(src, "ha") ? TIME_SRC_HA : TIME_SRC_NTP;
  }

  READ_BOOL(network, "mdns", nextNetwork.mdnsEnabled);
  READ_BOOL(network, "showIp", nextNetwork.showIPAtStartup);
  READ_BOOL(network, "dhcp", nextNetwork.useDHCP);
  if (!readBackupString(network, "hostname", sizeof(nextNetwork.hostname) - 1,
                        textValue, error, "network.hostname")) {
    sendJsonMessage(400, false, error.c_str());
    return;
  }
  sanitizeHostname(textValue, nextNetwork.hostname, sizeof(nextNetwork.hostname));

  const char* networkKeys[] = { "staticIp", "gateway", "subnet", "dns" };
  char* networkTargets[] = { nextNetwork.staticIP, nextNetwork.gateway,
                             nextNetwork.subnet, nextNetwork.dns };
  const size_t networkSizes[] = { sizeof(nextNetwork.staticIP), sizeof(nextNetwork.gateway),
                                  sizeof(nextNetwork.subnet), sizeof(nextNetwork.dns) };
  for (uint8_t i = 0; i < 4; i++) {
    char path[28];
    snprintf(path, sizeof(path), "network.%s", networkKeys[i]);
    if (!readBackupString(network, networkKeys[i], networkSizes[i] - 1,
                          textValue, error, path)) {
      sendJsonMessage(400, false, error.c_str());
      return;
    }
    const bool allowEmpty = nextNetwork.useDHCP || i == 3;
    if (!validIp(String(textValue), allowEmpty)) {
      sendJsonMessage(400, false,
                      "The backup contains an invalid static IPv4 configuration.");
      return;
    }
    strlcpy(networkTargets[i], textValue, networkSizes[i]);
  }

  READ_BOOL(deckIn, "header", nextHeader);
  bool nextDots = true;  // older backups: the defaults
  if (!deckIn["dots"].isNull()) READ_BOOL(deckIn, "dots", nextDots);
  bool nextCardIds = true;
  if (!deckIn["cardIds"].isNull()) READ_BOOL(deckIn, "cardIds", nextCardIds);
  bool nextSwipe = true;
  if (!deckIn["swipe"].isNull()) READ_BOOL(deckIn, "swipe", nextSwipe);
  QuickPanelMode nextQp = QP_OPEN;
  if (!deckIn["quickPanel"].isNull() && !quickPanelParse(deckIn["quickPanel"] | "", nextQp)) {
    sendJsonMessage(400, false, "deck.quickPanel must be open, pin or off");
    return;
  }
  // homeAfter in minutes is the 1.6.2-beta form.
  uint32_t nextHome = 0;
  if (!deckIn["homeAfterS"].isNull()) {
    if (!deckIn["homeAfterS"].is<uint32_t>() || !deckHomeAfterValid(deckIn["homeAfterS"].as<uint32_t>())) {
      sendJsonMessage(400, false, "deck.homeAfterS must be 0 or 10 to 86400 seconds");
      return;
    }
    nextHome = deckIn["homeAfterS"].as<uint32_t>();
  } else if (!deckIn["homeAfter"].isNull()) {
    if (!deckIn["homeAfter"].is<uint8_t>()) {
      sendJsonMessage(400, false, "deck.homeAfter must be 0 to 255 minutes");
      return;
    }
    nextHome = deckIn["homeAfter"].as<uint8_t>() * 60UL;
  }
  const String nextLook = deckIn["notifyLook"] | "banner";
  if (nextLook != "banner" && nextLook != "full") {
    sendJsonMessage(400, false, "deck.notifyLook must be banner or full");
    return;
  }
  String nextLang = "en";
  if (!deckIn["language"].isNull()) {
    nextLang = deckIn["language"] | "";
    bool known = false;
    for (size_t i = 0; i < langCount(); i++) known |= nextLang == langAt(i).code;
    if (!known) {
      sendJsonMessage(400, false, "deck.language is not a language of this firmware");
      return;
    }
  }
  bool nextPrinters = false;  // backups from before the Advanced page: the default
  bool nextFeatHa = true, nextFeatPc = true, nextFeatAgent = true;
  JsonObjectConst advanced = root["advanced"].as<JsonObjectConst>();
  if (!advanced.isNull() && !advanced["printers"].isNull()) READ_BOOL(advanced, "printers", nextPrinters);
  if (!advanced.isNull() && !advanced["featHa"].isNull()) READ_BOOL(advanced, "featHa", nextFeatHa);
  if (!advanced.isNull() && !advanced["featPc"].isNull()) READ_BOOL(advanced, "featPc", nextFeatPc);
  if (!advanced.isNull() && !advanced["featAgent"].isNull()) READ_BOOL(advanced, "featAgent", nextFeatAgent);
  bool nextWeather60 = false, nextCharts60 = false, nextClock60 = false, nextSmoothDisplay = false;
  if (!advanced.isNull() && !advanced["weather60"].isNull()) READ_BOOL(advanced, "weather60", nextWeather60);
  if (!advanced.isNull() && !advanced["charts60"].isNull()) READ_BOOL(advanced, "charts60", nextCharts60);
  if (!advanced.isNull() && !advanced["clock60"].isNull()) READ_BOOL(advanced, "clock60", nextClock60);
  if (!advanced.isNull() && !advanced["smoothDisplay"].isNull())
    READ_BOOL(advanced, "smoothDisplay", nextSmoothDisplay);
  PrinterSettings nextPrn;  // older backups: the defaults
  JsonObjectConst prnIn = root["printers"].as<JsonObjectConst>();
  if (!prnIn.isNull()) {
    READ_BOOL(prnIn, "errors", nextPrn.errors);
    READ_BOOL(prnIn, "errorsAll", nextPrn.errorsAll);
    READ_BOOL(prnIn, "errorWake", nextPrn.errorWake);
    READ_BOOL(prnIn, "follow", nextPrn.follow);
    if (!prnIn["followTurn"].isNull()) READ_INT(prnIn, "followTurn", 0, PRN_TURN_MAX, nextPrn.followTurnS, uint16_t);
    nextPrn.followTurnS = printerTurnClamp(nextPrn.followTurnS);
    if (!prnIn["followBack"].isNull())
      READ_INT(prnIn, "followBack", 0, PRN_BACK_MAX, nextPrn.followBackMin, uint8_t);
    READ_BOOL(prnIn, "coolAlert", nextPrn.coolAlert);
    READ_INT(prnIn, "coolTemp", PRN_COOL_MIN, PRN_COOL_MAX, nextPrn.coolTemp, uint8_t);
    JsonVariantConst price = prnIn["kwhPrice"], cur = prnIn["currency"];
    const float p = price.as<float>();
    if (!price.isNull() && (!price.is<float>() || !isfinite(p) || p < 0 || p > 100)) {
      sendJsonMessage(400, false, "printers.kwhPrice must be a number 0..100");
      return;
    }
    if (!cur.isNull() && (!cur.is<const char*>() || strlen(cur.as<const char*>()) >= sizeof(nextPrn.currency))) {
      sendJsonMessage(400, false, "printers.currency must be text of up to 7 bytes");
      return;
    }
    nextPrn.kwhPrice = price.isNull() ? 0 : p;
    strlcpy(nextPrn.currency, cur | "", sizeof(nextPrn.currency));
  }
  AudioSettings nextAudio;  // older backups: speaker off
  JsonObjectConst audio = root["audio"].as<JsonObjectConst>();
  if (!audio.isNull()) {
    READ_BOOL(audio, "enabled", nextAudio.enabled);
    READ_INT(audio, "volume", 0, 100, nextAudio.volume, uint8_t);
    if (strcmp(audio["volumeScale"] | "", "db") != 0) nextAudio.volume = audioVolumeFromLinear(nextAudio.volume);
    READ_BOOL(audio, "nightMute", nextAudio.nightMute);
    READ_BOOL(audio, "click", nextAudio.click);
    READ_BOOL(audio, "finished", nextAudio.finished);
    READ_BOOL(audio, "error", nextAudio.error);
    READ_BOOL(audio, "cooled", nextAudio.cooled);
    if (!audio["timer"].isNull()) READ_BOOL(audio, "timer", nextAudio.timer);
    if (!audio["wakeMs"].isNull()) READ_INT(audio, "wakeMs", 0, AUDIO_WAKE_MAX_MS, nextAudio.wakeMs, uint16_t);
    if (!audio["keepOnMs"].isNull())
      READ_INT(audio, "keepOnMs", AUDIO_KEEP_ON_MIN_MS, AUDIO_KEEP_ON_MAX_MS, nextAudio.keepOnMs, uint32_t);
    const char* const keys[] = {"fileFinished", "fileError", "fileCooled", "fileTimer"};
    char* const targets[] = {nextAudio.fileFinished, nextAudio.fileError, nextAudio.fileCooled, nextAudio.fileTimer};
    for (int i = 0; i < 4; i++) {
      const char* v = audio[keys[i]] | "";
      if (*v && !audioValidName(v)) {
        sendJsonMessage(400, false, "audio sound files must be .wav names");
        return;
      }
      strlcpy(targets[i], v, AUDIO_FILE_LEN);
    }
  }
  AgentSettings nextAgent = agentSettings;  // keeps the token and client id
  JsonObjectConst agent = root["agent"].as<JsonObjectConst>();
  if (!agent.isNull()) {
    READ_BOOL(agent, "enabled", nextAgent.enabled);
    const char* u = agent["url"] | "";
    if (strlen(u) >= sizeof(nextAgent.url)) {
      sendJsonMessage(400, false, "agent.url is too long");
      return;
    }
    strlcpy(nextAgent.url, u, sizeof(nextAgent.url));
    nextAgent.backend = !strcmp(agent["backend"] | "xiaozhi", "ha") ? AGENT_BACKEND_HA : AGENT_BACKEND_XIAOZHI;
    const char* pl = agent["pipeline"] | "";
    if (strlen(pl) >= sizeof(nextAgent.pipeline)) {
      sendJsonMessage(400, false, "agent.pipeline is too long");
      return;
    }
    strlcpy(nextAgent.pipeline, pl, sizeof(nextAgent.pipeline));
    if (!agent["pga"].isNull()) READ_INT(agent, "pga", 0, AGENT_PGA_MAX, nextAgent.pga, uint8_t);
    if (!agent["boost"].isNull()) READ_INT(agent, "boost", 0, AGENT_BOOST_MAX, nextAgent.boostDb, uint8_t);
    if (!agent["endPauseMs"].isNull())
      READ_INT(agent, "endPauseMs", AGENT_PAUSE_MIN_MS, AGENT_PAUSE_MAX_MS, nextAgent.endPauseMs, uint16_t);
    if (!agent["idleSec"].isNull()) READ_INT(agent, "idleSec", AGENT_IDLE_MIN_S, AGENT_IDLE_MAX_S, nextAgent.idleSec, uint8_t);
    if (!agent["chimes"].isNull()) READ_BOOL(agent, "chimes", nextAgent.chimes);
  }
  PresenceSettings nextPresence;  // older backups: never sleeps
  JsonObjectConst presence = root["presence"].as<JsonObjectConst>();
  if (!presence.isNull()) {
    READ_INT(presence, "sleep", 0, 1440, nextPresence.sleepMin, uint16_t);
    READ_INT(presence, "dim", 0, 100, nextPresence.dimPct, uint8_t);
    if (!presence["nightDim"].isNull()) READ_INT(presence, "nightDim", 0, 100, nextPresence.nightDimPct, uint8_t);
    READ_BOOL(presence, "pc", nextPresence.pc);
    if (!presence["printing"].isNull()) READ_BOOL(presence, "printing", nextPresence.printing);
    if (!presence["frame"].isNull()) READ_BOOL(presence, "frame", nextPresence.frame);
    if (!presence["frameClock"].isNull()) READ_BOOL(presence, "frameClock", nextPresence.frameClock);
    if (!presence["frameCorner"].isNull()) READ_INT(presence, "frameCorner", 0, 3, nextPresence.frameCorner, uint8_t);
    if (!presence["frameLarge"].isNull()) READ_BOOL(presence, "frameLarge", nextPresence.frameLarge);
    if (!presence["frameWeather"].isNull()) READ_BOOL(presence, "frameWeather", nextPresence.frameWeather);
    if (!presence["frameAnim"].isNull()) READ_BOOL(presence, "frameAnim", nextPresence.frameAnim);
    if (!presence["frameSource"].isNull()) READ_INT(presence, "frameSource", 0, 4, nextPresence.frameSource, uint8_t);
    if (!presence["page"].isNull()) READ_BOOL(presence, "page", nextPresence.page);
    for (const char* key : {"pageId", "wakePage"}) {
      if (presence[key].isNull()) continue;
      if (!presence[key].is<const char*>() || strlen(presence[key].as<const char*>()) > WAKE_PAGE_MAX) {
        sendJsonMessage(400, false, (String("invalid presence.") + key).c_str());
        return;
      }
      (strcmp(key, "pageId") ? nextPresence.wakePage : nextPresence.pageId) = presence[key].as<const char*>();
    }
    if (!presence["nightWake"].isNull()) READ_BOOL(presence, "nightWake", nextPresence.nightWake);
    if (!presence["nightWakeLevel"].isNull())
      READ_INT(presence, "nightWakeLevel", 0, 255, nextPresence.nightWakeLevel, uint8_t);
    if (!presence["frameEvery"].isNull()) {
      READ_INT(presence, "frameEvery", 1, 30, nextPresence.frameEvery, uint8_t);
      if (!validFrameEvery(nextPresence.frameEvery)) {
        sendJsonMessage(400, false, "Invalid frame interval.");
        return;
      }
    }
    size_t n = 0;
    for (JsonVariantConst v : presence["entities"].as<JsonArrayConst>()) {
      const String id = (const char*)(v | "");
      if (n >= MAX_PRESENCE_ENTITIES || !validEntityId(id)) {
        sendJsonMessage(400, false, "invalid presence.entities");
        return;
      }
      nextPresence.entities[n++] = id;
    }
  }
  MqttSettings nextMqtt;
  if (!root["mqtt"].isNull()) {
    JsonObjectConst mqtt = root["mqtt"].as<JsonObjectConst>();
    const char* host = nullptr;
    const char* user = nullptr;
    const char* prefix = nullptr;
    if (mqtt.isNull() || !readBackupBool(mqtt, "enabled", nextMqtt.enabled, error, "mqtt.enabled") ||
        !readBackupString(mqtt, "host", 80, host, error, "mqtt.host") ||
        !readBackupInteger(mqtt, "port", 1, 65535, integer, error, "mqtt.port") ||
        !readBackupString(mqtt, "user", 127, user, error, "mqtt.user") ||
        !readBackupString(mqtt, "prefix", 127, prefix, error, "mqtt.prefix")) {
      sendJsonMessage(400, false, error.length() ? error.c_str() : "Invalid MQTT settings");
      return;
    }
    nextMqtt.host = host;
    nextMqtt.port = (uint16_t)integer;
    nextMqtt.user = user;
    nextMqtt.prefix = prefix;
    if (!mqttNormalize(nextMqtt, error)) {
      sendJsonMessage(400, false, error.c_str());
      return;
    }
    const MqttSettings& stored = mqttSettings();
    if (nextMqtt.host == stored.host && nextMqtt.user == stored.user) nextMqtt.pass = stored.pass;
  }
#undef READ_INT
#undef READ_BOOL

  // Validate the deck before anything is applied, so a bad file changes nothing.
  String deckText;
  serializeJson(deckIn["config"], deckText);
  deck::DeckConfig parsed;
  String deckErr;
  if (!deck::deckConfigParse(deckText.c_str(), deckText.length(), parsed, &deckErr)) {
    sendJsonMessage(400, false, ("The deck in the backup is invalid: " + deckErr).c_str());
    return;
  }
  if (!deckApplyConfig(deckText, deckErr)) {
    sendJsonMessage(500, false, ("Could not store the deck: " + deckErr).c_str());
    return;
  }

  if (!mqttSaveSettings(nextMqtt)) {
    sendJsonMessage(500, false, "Could not store MQTT settings");
    return;
  }
  deck::wallInvalidateJobs();
  dispSettings = nextDisplay;
  netSettings = nextNetwork;
  timeSource = nextTimeSource;
  backlightSettings = nextBacklight;
  ledSettings = nextLed;
  hapticSettings = nextHaptic;
  tofSettings = nextTof;
  tempHumSettings = nextTempHum;
#if BOARD_HAS_ENCODER
  stopEncoders();
  std::copy_n(nextEncoders, ENCODER_COUNT, encoderSettings);
  encoderPopupSettings = nextPopup;
#endif
  brightness = nextBrightness;
  advSettings.printers = nextPrinters;
  advSettings.featHa = nextFeatHa;
  advSettings.featPc = nextFeatPc;
  advSettings.featAgent = nextFeatAgent;
  advSettings.weather60 = nextWeather60;
  advSettings.charts60 = nextCharts60;
  advSettings.clock60 = nextClock60;
  advSettings.smoothDisplay = nextSmoothDisplay;
  printerSettings = nextPrn;
  presenceSettings = nextPresence;
  audioSettings = nextAudio;
  agentSettings = nextAgent;
  saveSettings();
#if BOARD_HAS_ENCODER
  deckEncodersApply();
#endif
  deckSetHeader(nextHeader);
  deckSetPageDots(nextDots);
  deckSetCardIds(nextCardIds);
  deckSetPageSwipe(nextSwipe);
  deckSetQuickPanel(nextQp);
  deckSetHomeAfter(nextHome);
  deckSetNotifyLook(nextLook == "full" ? NOTIFY_FULL : NOTIFY_BANNER);
  deckSetLanguage(nextLang.c_str());
  setupDone();
  if (!doc["display"]["dailyMax"].isNull()) deck::dailyLimitPicked();

  sendJsonMessage(200, true,
                  "Configuration restored. WiFi credentials were preserved. Restarting.",
                  true);
  scheduleRestart(1800);
}

// ---------------------------------------------------------------------------
//  Save handlers
// ---------------------------------------------------------------------------
// Screen page: brightness, night schedule, sleep.
static void handleSaveLight() {
  PresenceSettings nextPresence;
  // The photo frame's own settings are on the Wallpapers page.
  nextPresence.frameEvery = presenceSettings.frameEvery;
  nextPresence.frameClock = presenceSettings.frameClock;
  nextPresence.frameCorner = presenceSettings.frameCorner;
  nextPresence.frameLarge = presenceSettings.frameLarge;
  nextPresence.frameWeather = presenceSettings.frameWeather;
  nextPresence.frameAnim = presenceSettings.frameAnim;
  nextPresence.frameSource = presenceSettings.frameSource;
  nextPresence.wakePage = server.arg("sleepWakePage");
  nextPresence.wakePage.trim();
  nextPresence.pageId = server.arg("sleepPage");
  nextPresence.pageId.trim();
  nextPresence.page = server.arg("sleepMode") == "page";
  const bool wakeUsed = nextPresence.page || server.arg("sleepMode") == "frame";
  if ((nextPresence.page && (!nextPresence.pageId.length() || nextPresence.pageId.length() > WAKE_PAGE_MAX)) ||
      (wakeUsed && nextPresence.wakePage.length() > WAKE_PAGE_MAX)) {
    sendJsonMessage(400, false, "Choose a page with a shorter id.");
    return;
  }
  if (nextPresence.pageId.length() > WAKE_PAGE_MAX) nextPresence.pageId = "";
  if (nextPresence.wakePage.length() > WAKE_PAGE_MAX) nextPresence.wakePage = "";
  nextPresence.sleepMin = (uint16_t)clampedArg("sleepMin", presenceSettings.sleepMin, 0, 1440);
  const bool dim = server.arg("sleepMode") == "dim" || (nextPresence.page && server.hasArg("sleepPageDim"));
  nextPresence.dimPct = dim ? (uint8_t)clampedArg("sleepDim", 10, 1, 100) : 0;
  if (nextPresence.dimPct && server.hasArg("sleepNightOn"))
    nextPresence.nightDimPct = (uint8_t)clampedArg("sleepNightDim", 5, 0, 100);
  nextPresence.pc = server.hasArg("presencePc");
  nextPresence.printing = server.hasArg("presencePrinting");
  nextPresence.nightWake = server.hasArg("nightWake");
  nextPresence.nightWakeLevel =
    (uint8_t)clampedArg("nightWakeLevel", presenceSettings.nightWakeLevel, 1, 255);
  nextPresence.frame = server.arg("sleepMode") == "frame";
  size_t n = 0;
  for (size_t i = 0; i < MAX_PRESENCE_ENTITIES; i++) {
    String id = server.arg("presence" + String(i));
    id.trim();
    if (!id.length()) continue;
    if (!validEntityId(id)) {
      sendJsonMessage(400, false, "A presence entity is not an entity id (domain.object).");
      return;
    }
    nextPresence.entities[n++] = id;
  }

  brightness = (uint8_t)clampedArg("brightness", brightness, 0, 255);
  backlightSettings.nightEnabled = server.hasArg("nightEnabled") ? 1 : 0;
  backlightSettings.nightBrightness =
    (uint8_t)clampedArg("nightBrightness", backlightSettings.nightBrightness, 0, 255);
  backlightSettings.nightStartMinute =
    minuteOfDayArg("nightStart", backlightSettings.nightStartMinute);
  backlightSettings.nightEndMinute =
    minuteOfDayArg("nightEnd", backlightSettings.nightEndMinute);
  presenceSettings = nextPresence;
  saveSettings();
  refreshBacklightControl();  // re-evaluates both night intervals
  deckPresenceApply();
  sendJsonMessage(200, true, "Brightness and sleep settings applied.");
}

// Hardware page: status LED, vibration motor, speaker.
#if BOARD_HAS_ENCODER
static bool readEncoderPopupForm(EncoderPopupSettings& p) {
  p.style = clampedArg("encPopupStyle", p.style, ENCODER_POPUP_DROPLET, ENCODER_POPUP_CARD);
  p.size = clampedArg("encPopupSize", p.size, 0, 2);
  p.opacity = clampedArg("encPopupOpacity", p.opacity, 40, 100);
  p.speed = clampedArg("encPopupSpeed", p.speed, 50, 200);
  p.holdMs = clampedArg("encPopupHoldMs", p.holdMs, 800, 4000);
  p.anim = clampedArg("encPopupAnim", p.anim, ENCODER_POPUP_STYLE, ENCODER_POPUP_POP);
  p.entityColor = server.hasArg("encPopupEntityColor");
  if (server.hasArg("encPopupAccentColor")) {
    const String color = server.arg("encPopupAccentColor");
    if (color.length() != 7 || color[0] != '#' ||
        strspn(color.c_str() + 1, "0123456789abcdefABCDEF") != 6) {
      sendJsonMessage(400, false, "Choose a valid popup accent colour.");
      return false;
    }
    p.accentColor = strtoul(color.c_str() + 1, nullptr, 16);
  }
  return true;
}

static void handleEncoderPreview() {
  EncoderPopupSettings popup = encoderPopupSettings;
  if (!readEncoderPopupForm(popup)) return;
  const size_t index = clampedArg("encoder", 0, 0, ENCODER_COUNT - 1);
  const uint8_t position = clampedArg("popupY", encoderSettings[index].popupY, 5, 95);
  const uint8_t edge = clampedArg("edge", encoderSettings[index].edge, 0, 1);
  deckEncoderPreview(index, position, edge, popup);
  sendJsonMessage(200, true, "Popup preview requested.");
}

static bool readEncoderForm(EncoderSettings* items) {
  for (size_t i = 0; i < ENCODER_COUNT; i++) {
    const String prefix = String("enc") + i;
    if (!server.hasArg("encodersPresent") && !server.hasArg(prefix + "enabled") &&
        !server.hasArg(prefix + "pinA") && !server.hasArg(prefix + "pinB")) continue;
    EncoderSettings& s = items[i];
    s.enabled = server.hasArg(prefix + "enabled");
    s.reverse = server.hasArg(prefix + "reverse");
    const char* const fields[] = {"pinA", "pinB", "pinKey"};
    uint8_t* const pins[] = {&s.pinA, &s.pinB, &s.pinKey};
    for (size_t j = 0; j < 3; j++) {
      const String arg = prefix + fields[j];
      if (!server.hasArg(arg)) continue;
      const String text = server.arg(arg);
      char* end;
      const long pin = strtol(text.c_str(), &end, 10);
      if (!text.length() || *end || pin < 0 || pin > GPIO_PIN_MAX) {
        sendJsonMessage(400, false, (String("Invalid GPIO for Encoder ") + (i + 1) + ".").c_str());
        return false;
      }
      *pins[j] = pin;
    }
    s.mode = clampedArg((prefix + "mode").c_str(), s.mode, ENCODER_FOLLOW, ENCODER_DECK);
    s.stepPct = clampedArg((prefix + "stepPct").c_str(), s.stepPct, 1, 25);
    s.popupY = clampedArg((prefix + "popupY").c_str(), s.popupY, 5, 95);
    s.edge = clampedArg((prefix + "edge").c_str(), s.edge, 0, 1);
    if (server.hasArg(prefix + "countsPerDetent")) {
      const String counts = server.arg(prefix + "countsPerDetent");
      s.countsPerDetent = counts == "2" ? 2 : counts == "4" ? 4 : 0;
    }
    if (server.hasArg(prefix + "entity")) {
      String entity = server.arg(prefix + "entity");
      entity.trim();
      if (entity.length() >= sizeof(s.entity)) {
        sendJsonMessage(400, false, (String("Encoder ") + (i + 1) + " entity ID is too long.").c_str());
        return false;
      }
      strlcpy(s.entity, entity.c_str(), sizeof(s.entity));
    }
  }
  return true;
}
#endif

static void handleSaveHardware() {
  LedSettings nextLed = ledSettings;
  nextLed.enabled = server.hasArg("ledEnabled") ? 1 : 0;
  nextLed.pin = (uint8_t)clampedArg("ledPin", nextLed.pin, 0, GPIO_PIN_MAX);
  nextLed.brightness = (uint8_t)clampedArg("ledBrightness", nextLed.brightness, 0, 255);
  nextLed.nightEnabled = server.hasArg("ledNightEnabled") ? 1 : 0;
  nextLed.nightBrightness =
    (uint8_t)clampedArg("ledNightBrightness", nextLed.nightBrightness, 0, 255);
  nextLed.nightStartMinute = minuteOfDayArg("ledNightStart", nextLed.nightStartMinute);
  nextLed.nightEndMinute = minuteOfDayArg("ledNightEnd", nextLed.nightEndMinute);
  nextLed.followDisplay = server.hasArg("ledFollowDisplay") ? 1 : 0;
  nextLed.offlineOff = server.hasArg("ledOfflineOff") ? 1 : 0;
  if (nextLed.enabled && !ledPinAllowed(nextLed.pin)) {
    sendJsonMessage(400, false,
                    "That LED GPIO is reserved, in use, or unsupported on this board.");
    return;
  }
  HapticSettings nextHaptic = hapticSettings;
  nextHaptic.enabled = server.hasArg("hapticEnabled");
  nextHaptic.pin = (uint8_t)clampedArg("hapticPin", nextHaptic.pin, 0, GPIO_PIN_MAX);
  nextHaptic.strength = (uint8_t)clampedArg("hapticStrength", nextHaptic.strength, HAPTIC_MIN_STRENGTH, 100);
  nextHaptic.pulseMs = (uint8_t)clampedArg("hapticMs", nextHaptic.pulseMs, HAPTIC_MIN_MS, HAPTIC_MAX_MS);
  if (nextHaptic.enabled && !ledPinAllowed(nextHaptic.pin)) {
    sendJsonMessage(400, false,
                    "That vibration motor GPIO is reserved, in use, or unsupported on this board.");
    return;
  }
  if (nextHaptic.enabled && nextLed.enabled && nextHaptic.pin == nextLed.pin) {
    sendJsonMessage(400, false, "The status LED and the vibration motor cannot share a GPIO.");
    return;
  }
  TofSettings nextTof = tofSettings;
  nextTof.enabled = server.hasArg("tofEnabled");
  nextTof.sdaPin = (uint8_t)clampedArg("tofSda", nextTof.sdaPin, 0, GPIO_PIN_MAX);
  nextTof.sclPin = (uint8_t)clampedArg("tofScl", nextTof.sclPin, 0, GPIO_PIN_MAX);
#if BOARD_HAS_ENCODER
  EncoderSettings nextEncoders[ENCODER_COUNT];
  EncoderPopupSettings nextPopup = encoderPopupSettings;
  std::copy_n(encoderSettings, ENCODER_COUNT, nextEncoders);
  if (!readEncoderForm(nextEncoders) ||
      !validateEncoders(nextEncoders, nextLed, nextHaptic, dispSettings.sdCard)) return;
  if (server.hasArg("encodersPresent") && server.hasArg("encPopupStyle") &&
      !readEncoderPopupForm(nextPopup)) return;
#endif
  if (nextTof.enabled) {
    // Both pins nonzero, distinct, not reserved, no clash with LED/haptic/encoder pins.
    const uint8_t tofPins[2] = {nextTof.sdaPin, nextTof.sclPin};
    if (nextTof.sdaPin == 0 || nextTof.sclPin == 0) {
      sendJsonMessage(400, false, "The ToF sensor needs two GPIOs for SDA and SCL.");
      return;
    }
    if (nextTof.sdaPin == nextTof.sclPin) {
      sendJsonMessage(400, false, "ToF SDA and SCL cannot share a GPIO.");
      return;
    }
    for (uint8_t pin : tofPins) {
      if (!ledPinAllowed(pin)) {
        sendJsonMessage(400, false, "That ToF GPIO is reserved, in use, or unsupported on this board.");
        return;
      }
      if (nextLed.enabled && nextLed.pin == pin) {
        sendJsonMessage(400, false, "The status LED and the ToF sensor cannot share a GPIO.");
        return;
      }
      if (nextHaptic.enabled && nextHaptic.pin == pin) {
        sendJsonMessage(400, false, "The vibration motor and the ToF sensor cannot share a GPIO.");
        return;
      }
#if BOARD_HAS_ENCODER
      for (const EncoderSettings& enc : nextEncoders) {
        if (!enc.enabled) continue;
        if (enc.pinA == pin || enc.pinB == pin || enc.pinKey == pin) {
          sendJsonMessage(400, false, "An encoder and the ToF sensor cannot share a GPIO.");
          return;
        }
      }
#endif
    }
  }

  // Optional DHT temperature/humidity sensor.
  TempHumSettings nextTempHum = tempHumSettings;
  nextTempHum.enabled = server.hasArg("thsEnabled");
  nextTempHum.pin = (uint8_t)clampedArg("thsPin", nextTempHum.pin, 0, GPIO_PIN_MAX);
  nextTempHum.model = (uint8_t)clampedArg("thsModel", nextTempHum.model, 0, 1);
  if (nextTempHum.enabled) {
    // Nonzero allowed pin; no clash with LED/haptic/encoder pins.
    if (nextTempHum.pin == 0) {
      sendJsonMessage(400, false, "The temperature/humidity sensor needs a GPIO.");
      return;
    }
    if (!ledPinAllowed(nextTempHum.pin)) {
      sendJsonMessage(400, false,
                      "That temperature/humidity GPIO is reserved, in use, or unsupported on this board.");
      return;
    }
    if (nextLed.enabled && nextLed.pin == nextTempHum.pin) {
      sendJsonMessage(400, false, "The status LED and the temperature/humidity sensor cannot share a GPIO.");
      return;
    }
    if (nextHaptic.enabled && nextHaptic.pin == nextTempHum.pin) {
      sendJsonMessage(400, false, "The vibration motor and the temperature/humidity sensor cannot share a GPIO.");
      return;
    }
    if (nextTof.enabled && (nextTof.sdaPin == nextTempHum.pin || nextTof.sclPin == nextTempHum.pin)) {
      sendJsonMessage(400, false, "The proximity sensor and the temperature/humidity sensor cannot share a GPIO.");
      return;
    }
#if BOARD_HAS_ENCODER
    for (const EncoderSettings& enc : nextEncoders) {
      if (!enc.enabled) continue;
      if (enc.pinA == nextTempHum.pin || enc.pinB == nextTempHum.pin || enc.pinKey == nextTempHum.pin) {
        sendJsonMessage(400, false, "An encoder and the temperature/humidity sensor cannot share a GPIO.");
        return;
      }
    }
#endif
  }
  String ledEntity = server.arg("ledEntity");
  ledEntity.trim();
  if (ledEntity.length() && !ledEntity.startsWith("input_boolean.") &&
      !ledEntity.startsWith("input_number.") && !ledEntity.startsWith("light.")) {
    sendJsonMessage(400, false, "The LED entity must be an input_boolean, input_number or light.");
    return;
  }
  AudioSettings nextAudio = audioSettings;
  nextAudio.enabled = server.hasArg("audioEnabled");
  nextAudio.volume = (uint8_t)clampedArg("audioVolume", nextAudio.volume, 0, 100);
  nextAudio.nightMute = server.hasArg("audioNight");
  nextAudio.click = server.hasArg("audioClick");
  nextAudio.finished = server.hasArg("audioFinished");
  nextAudio.error = server.hasArg("audioError");
  nextAudio.cooled = server.hasArg("audioCooled");
  nextAudio.timer = server.hasArg("audioTimer");
  nextAudio.wakeMs = (uint16_t)clampedArg("audioWakeMs", nextAudio.wakeMs, 0, AUDIO_WAKE_MAX_MS);
  nextAudio.keepOnMs = (uint32_t)clampedArg("audioKeepOnMs", nextAudio.keepOnMs, AUDIO_KEEP_ON_MIN_MS,
                                            AUDIO_KEEP_ON_MAX_MS);
  const char* const fields[] = {"audioFileFinished", "audioFileError", "audioFileCooled", "audioFileTimer"};
  char* const targets[] = {nextAudio.fileFinished, nextAudio.fileError, nextAudio.fileCooled, nextAudio.fileTimer};
  for (int i = 0; i < 4; i++) {
    const String v = server.arg(fields[i]);
    if (v.length() && !audioValidName(v)) {
      sendJsonMessage(400, false, "Pick a sound from the list.");
      return;
    }
    strlcpy(targets[i], v.c_str(), AUDIO_FILE_LEN);
  }
  ledSettings = nextLed;
  hapticSettings = nextHaptic;
  tofSettings = nextTof;
  tempHumSettings = nextTempHum;
#if BOARD_HAS_ENCODER
  // Release old encoder pins before LED and haptic claim their new pins.
  stopEncoders();
  std::copy_n(nextEncoders, ENCODER_COUNT, encoderSettings);
  encoderPopupSettings = nextPopup;
#endif
  audioSettings = nextAudio;
  if (!ledEntity.length()) ledSetHaLevel(LED_HA_NONE);  // the saved level replaces one set over MQTT
  saveSettings();
  initLed();
  initHaptic();
#if BOARD_HAS_ENCODER
  initEncoders();
  deckEncodersApply();
#endif
  applyTofSettings();  // stop old sensor/bus if it was on; re-init if now enabled
  audioInit();
  thsBegin();  // re-init the optional temperature/humidity sensor; safe when disabled
  refreshBacklightControl();  // the LED's own night interval
  String err;
  if (!deckSetLedEntity(ledEntity, err)) {
    sendJsonMessage(500, false, ("Saved, but the LED entity was not stored: " + err).c_str());
    return;
  }
  sendJsonMessage(200, true, "Hardware settings applied.");
}

// Home Assistant page: the MQTT broker.
static void handleSaveMqtt() {
  MqttSettings next = mqttSettings();
  next.enabled = server.hasArg("mqttEnabled");
  next.host = server.arg("mqttHost");
  const String port = server.arg("mqttPort");
  bool digits = port.length() > 0 && port.length() <= 5;
  for (size_t i = 0; i < port.length(); i++) digits = digits && isDigit(port[i]);
  if (!digits || port.toInt() < 1 || port.toInt() > 65535) {
    sendJsonMessage(400, false, "MQTT port must be 1..65535");
    return;
  }
  next.port = (uint16_t)port.toInt();
  next.user = server.arg("mqttUser");
  next.prefix = server.arg("mqttPrefix");
  if (server.hasArg("mqttClearPass")) next.pass = "";
  else if (server.arg("mqttPass").length()) next.pass = server.arg("mqttPass");
  String error;
  if (!mqttNormalize(next, error)) {
    sendJsonMessage(400, false, error.c_str());
    return;
  }
  if (!mqttSaveSettings(next)) {
    sendJsonMessage(500, false, "Could not store MQTT settings");
    return;
  }
  sendJsonMessage(200, true, "MQTT settings applied.");
}

// General page (posts to the old /save/advanced).
static void handleSaveAdvanced() {
  QuickPanelMode qp = deckQuickPanel();
  if (server.hasArg("quickPanel") && !quickPanelParse(server.arg("quickPanel").c_str(), qp)) {
    sendJsonMessage(400, false, "Unknown quick panel setting");
    return;
  }
  const String homeArg = server.arg("homeAfterS");
  bool homeOk = homeArg.length() > 0 && homeArg.length() <= 5;
  for (size_t i = 0; i < homeArg.length(); i++) homeOk &= isdigit((unsigned char)homeArg[i]) != 0;
  const long home = server.hasArg("homeAfterS") ? (homeOk ? homeArg.toInt() : -1) : (long)deckHomeAfter();
  if (home < 0 || !deckHomeAfterValid((uint32_t)home)) {
    sendJsonMessage(400, false, "Unknown home page delay");
    return;
  }
  deckSetPrinters(server.hasArg("printers"));
  if (server.hasArg("featForm")) {
    advSettings.featHa = server.hasArg("featHa");
    advSettings.featPc = server.hasArg("featPc");
    advSettings.featAgent = server.hasArg("featAgent");
  }
  // headerWas: the value the portal loaded; untouched, it must not undo a quick panel switch.
  const bool header = server.hasArg("header");
  if (!server.hasArg("headerWas") || header != (server.arg("headerWas") == "1")) deckSetHeader(header);
  deckSetPageDots(server.hasArg("dots"));
  deckSetCardIds(server.hasArg("cardIds"));
  deckSetPageSwipe(server.hasArg("swipe"));
  deckSetQuickPanel(qp);
  deckSetHomeAfter((uint32_t)home);
  if (server.hasArg("notifyLook")) deckSetNotifyLook(server.arg("notifyLook") == "full" ? NOTIFY_FULL : NOTIFY_BANNER);
  if (server.hasArg("language")) deckSetLanguage(server.arg("language").c_str());
  saveSettings();
  sendJsonMessage(200, true, "General settings applied.");
}

static void handleLedPreview() {
  const bool enabled = server.hasArg("ledEnabled");
  const uint8_t pin = (uint8_t)clampedArg("ledPin", ledSettings.pin, 0, GPIO_PIN_MAX);
  const uint8_t level =
    (uint8_t)clampedArg("ledBrightness", ledSettings.brightness, 0, 255);
  if (server.hasArg("stop")) {
    clearLedPreview();
    sendJsonMessage(200, true, "Preview ended.");
    return;
  }
  if (enabled && (!ledPinAllowed(pin) || (hapticSettings.enabled && hapticSettings.pin == pin) ||
                  (tempHumSettings.enabled && tempHumSettings.pin == pin) || encoderUsesPin(pin))) {
    sendJsonMessage(400, false,
                    "That LED GPIO is reserved, in use, or unsupported on this board.");
    return;
  }
  previewLed(enabled, pin, level);
  sendJsonMessage(200, true, "Preview applied.");
}

static void handleHapticTest() {
  const uint8_t pin = (uint8_t)clampedArg("hapticPin", hapticSettings.pin, 0, GPIO_PIN_MAX);
  const uint8_t strength =
    (uint8_t)clampedArg("hapticStrength", hapticSettings.strength, HAPTIC_MIN_STRENGTH, 100);
  const uint8_t ms = (uint8_t)clampedArg("hapticMs", hapticSettings.pulseMs, HAPTIC_MIN_MS, HAPTIC_MAX_MS);
  if ((tempHumSettings.enabled && tempHumSettings.pin == pin) || !hapticTest(pin, strength, ms)) {
    sendJsonMessage(400, false,
                    "That vibration motor GPIO is reserved, in use, or unsupported on this board.");
    return;
  }
  sendJsonMessage(200, true, "Pulse sent.");
}

static bool multipartRequest();

// Speaker: status and sound files, Test buttons, WAV upload and delete.
static void handleAudioGet() {
  JsonDocument doc;
  audioStatusJson(doc["status"].to<JsonObject>());
  audioSayStatusJson(doc["status"].as<JsonObject>());
  doc["dir"] = audioDir();
  doc["onSd"] = deck::wallOnSd();
  doc["free"] = deck::wallFreeBytes();
  audioFilesJson(doc["files"].to<JsonArray>());
  sendJson(doc);
}

static void handleAudioTest() {
  const uint8_t vol = (uint8_t)clampedArg("vol", audioSettings.volume, 0, 100);
  const String kind = server.arg("kind");
  if (kind == "tone") {
    if (!audioPlayTone((uint16_t)clampedArg("hz", 880, 50, 10000), (uint16_t)clampedArg("ms", 400, 10, 5000), vol)) {
      sendJsonMessage(500, false, "The audio task did not start.");
      return;
    }
    sendJsonMessage(200, true, "Playing.");
    return;
  }
  AudioSound s;
  String err;
  if (!audioSoundByName(kind, s)) err = "unknown sound";
  else if (!audioTest(s, vol, server.arg("file"), err)) {}
  else {
    sendJsonMessage(200, true, "Playing.");
    return;
  }
  sendJsonMessage(400, false, err.c_str());
}

static void handleAgentGet() {
  JsonDocument doc;
  JsonObject st = doc["status"].to<JsonObject>();
  agentStatusJson(st);
  agentSettingsJson(doc["settings"].to<JsonObject>());
  sendJson(doc);
}

// Form save from the AI Agent page; an empty token field keeps the stored one.
static void handleSaveAgent() {
  AgentSettings next = agentSettings;
  next.enabled = server.hasArg("agentEnabled");
  if (server.hasArg("agentBackend"))
    next.backend = server.arg("agentBackend") == "ha" ? AGENT_BACKEND_HA : AGENT_BACKEND_XIAOZHI;
  if (server.hasArg("agentPipeline")) {
    String p = server.arg("agentPipeline");
    p.trim();
    strlcpy(next.pipeline, p.c_str(), sizeof(next.pipeline));
  }
  if (server.hasArg("agentUrl")) {
    String u = server.arg("agentUrl");
    u.trim();
    strlcpy(next.url, u.c_str(), sizeof(next.url));
  }
  const String tok = server.arg("agentToken");
  if (tok.length()) strlcpy(next.token, tok.c_str(), sizeof(next.token));
  if (server.hasArg("agentTokenClear")) next.token[0] = 0;
  next.pga = (uint8_t)clampedArg("agentPga", next.pga, 0, AGENT_PGA_MAX);
  next.boostDb = (uint8_t)clampedArg("agentBoost", next.boostDb, 0, AGENT_BOOST_MAX);
  next.endPauseMs = (uint16_t)clampedArg("agentPause", next.endPauseMs, AGENT_PAUSE_MIN_MS, AGENT_PAUSE_MAX_MS);
  next.idleSec = (uint8_t)clampedArg("agentIdle", next.idleSec, AGENT_IDLE_MIN_S, AGENT_IDLE_MAX_S);
  next.chimes = server.hasArg("agentChimes");
  if (next.enabled && next.backend == AGENT_BACKEND_XIAOZHI && strncmp(next.url, "ws://", 5) != 0) {
    sendJsonMessage(400, false, "The server address must start with ws://");
    return;
  }
  if (next.enabled && next.backend == AGENT_BACKEND_HA && (!deck::haUrl().length() || !deck::haHasToken())) {
    sendJsonMessage(400, false, "Connect Home Assistant on the Deck page first.");
    return;
  }
  if (!next.enabled) agentStop();
  agentSettings = next;
  saveSettings();
  sendJsonMessage(200, true, "Saved.");
}

static void handleAgentStart() {
  if (!agentAvailable()) {
    sendJsonMessage(400, false, "The AI agent is off or this board has no microphones.");
    return;
  }
  agentStart();
  sendJsonMessage(200, true, "Starting.");
}

static void handleAgentMicTest() {
  if (!agentHasMic()) {
    sendJsonMessage(400, false, "This board has no microphones.");
    return;
  }
  agentMicTest((uint8_t)clampedArg("pga", agentSettings.pga, 0, AGENT_PGA_MAX),
               (uint8_t)clampedArg("boost", agentSettings.boostDb, 0, AGENT_BOOST_MAX));
  sendJsonMessage(200, true, "Listening for 20 s.");
}

static void handleAgentGain() {
  agentAudioSetGain((uint8_t)clampedArg("pga", agentSettings.pga, 0, AGENT_PGA_MAX),
                    (uint8_t)clampedArg("boost", agentSettings.boostDb, 0, AGENT_BOOST_MAX));
  sendJsonMessage(200, true, "Gain set.");
}

// Debug: the last 30 s of a conversation, left = microphones, right = speaker.
static void handleAgentRecord() {
  const uint32_t frames = agentAudioRecFrames();
  if (!frames) {
    server.send(404, "text/plain", "nothing recorded yet");
    return;
  }
  const uint32_t bytes = frames * 4;
  uint8_t h[44];
  auto u32 = [&](int o, uint32_t v) { memcpy(h + o, &v, 4); };
  auto u16 = [&](int o, uint16_t v) { memcpy(h + o, &v, 2); };
  memcpy(h, "RIFF", 4); u32(4, 36 + bytes); memcpy(h + 8, "WAVEfmt ", 8);
  u32(16, 16); u16(20, 1); u16(22, 2); u32(24, AGENT_RATE); u32(28, AGENT_RATE * 4); u16(32, 4); u16(34, 16);
  memcpy(h + 36, "data", 4); u32(40, bytes);
  server.setContentLength(44 + bytes);
  server.send(200, "audio/wav", "");
  server.sendContent((const char*)h, 44);
  static int16_t buf[2048];
  for (uint32_t f = 0; f < frames; f += 1024) {
    const uint32_t n = min<uint32_t>(1024, frames - f);
    agentAudioRecRead(f, buf, n);
    server.sendContent((const char*)buf, n * 4);
  }
}

static void handleAgentStop() {
  agentStop();
  sendJsonMessage(200, true, "Stopping.");
}

static void handleAudioStop() {
  audioStop();
  sendJsonMessage(200, true, "Stopped.");
}

static File audioUpload;
static String audioUploadError;
static bool audioUploadDone;
static uint64_t audioUploadRoom;
static constexpr uint32_t AUDIO_MAX_UPLOAD = 4u * 1024 * 1024;
static String audioUploadPath() { return String(audioDir()) + "/upload.up"; }

static void handleAudioUpload() {
  if (!multipartRequest()) return;
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    audioUploadError = "";
    audioUploadDone = false;
    if (audioUpload) audioUpload.close();
    if (!deck::wallOnSd() && !deck::deckFsReady()) audioUploadError = "file system not available";
    else if (!audioValidName(server.arg("n"))) audioUploadError = "the name must be letters, digits, - _ . and end in .wav";
    else {
      if (deck::wallOnSd()) deck::wallFs().mkdir("/touchdeck");
      deck::wallFs().mkdir(audioDir());
      deck::wallFs().remove(audioUploadPath());
      audioUploadRoom = deck::wallFreeBytes();
      audioUpload = deck::wallFs().open(audioUploadPath(), "w");
      if (!audioUpload) audioUploadError = "cannot create the file";
    }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    esp_task_wdt_reset();
    if (audioUploadError.length() || !audioUpload) return;
    const uint32_t size = audioUpload.size() + up.currentSize;
    if (size > AUDIO_MAX_UPLOAD) audioUploadError = "the file is larger than 4 MB";
    else if (audioUploadRoom < deck::WALL_RESERVE + size) audioUploadError = "storage full";
    else if (audioUpload.write(up.buf, up.currentSize) != up.currentSize) audioUploadError = "storage full";
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    if (audioUpload) audioUpload.close();
    if (up.status == UPLOAD_FILE_ABORTED) audioUploadError = "upload aborted";
    audioUploadDone = up.status == UPLOAD_FILE_END && !audioUploadError.length();
  }
}

static void handleAudioUploadFinish() {
  const String name = server.arg("n");
  String err = audioUploadError;
  const bool done = audioUploadDone;
  audioUploadError = "";
  audioUploadDone = false;
  if (!err.length() && (!multipartRequest() || !done)) err = "expected a WAV file upload";
  if (!err.length() && !audioValidName(name)) err = "the name must be letters, digits, - _ . and end in .wav";
  // The upload is checked before it replaces a stored sound of the same name.
  uint32_t rate, ms;
  uint8_t ch;
  if (!err.length()) audioProbeFile(audioUploadPath(), rate, ch, ms, err);
  if (!err.length()) {
    const String path = String(audioDir()) + "/" + name;
    deck::wallFs().remove(path);
    if (!deck::wallFs().rename(audioUploadPath(), path)) err = "could not store the file";
    audioFilesChanged();
  }
  if (err.length()) {
    deck::wallFs().remove(audioUploadPath());
    sendJsonMessage(400, false, err.c_str());
    return;
  }
  sendJsonMessage(200, true, "Sound stored.");
}

static void handleAudioDelete() {
  const String name = server.arg("n");
  if (!audioValidName(name) || !deck::wallFs().remove(String(audioDir()) + "/" + name)) {
    sendJsonMessage(404, false, "sound not found");
    return;
  }
  // Events that used it go back to the built-in sound.
  bool changed = false;
  for (char* f : {audioSettings.fileFinished, audioSettings.fileError, audioSettings.fileCooled, audioSettings.fileTimer})
    if (name == f) {
      f[0] = 0;
      changed = true;
    }
  if (changed) saveSettings();
  audioFilesChanged();
  sendJsonMessage(200, true, changed ? "Sound deleted; its events use the built-in sound." : "Sound deleted.");
}

// Printers page: errors, bed cooled alert, energy price.
static void handleSavePrinters() {
  PrinterSettings next = printerSettings;
  next.errors = server.hasArg("prnErrors");
  next.errorsAll = server.hasArg("prnErrorsAll");
  next.errorWake = server.hasArg("prnErrorWake");
  next.follow = server.hasArg("prnFollow");
  next.followTurnS = printerTurnClamp(clampedArg("prnFollowTurn", next.followTurnS, 0, PRN_TURN_MAX));
  // Both are greyed, so not posted, while follow is off: the stored value stays.
  if (server.arg("prnBack") == "cool") next.followBackMin = 0;
  else if (server.arg("prnBack") == "min")
    next.followBackMin = (uint8_t)clampedArg("prnBackMin", max<int>(next.followBackMin, 1), 1, PRN_BACK_MAX);
  next.coolAlert = server.hasArg("prnCool");
  next.coolTemp = (uint8_t)clampedArg("prnCoolTemp", next.coolTemp, PRN_COOL_MIN, PRN_COOL_MAX);
  if (!parsePrice(server.arg("prnKwhPrice"), next.kwhPrice)) {
    sendJsonMessage(400, false, "Price per kWh must be a number from 0 to 100");
    return;
  }
  String cur = server.arg("prnCurrency");
  cur.trim();
  if (cur.length() >= sizeof(next.currency)) {
    sendJsonMessage(400, false, "Currency: up to 7 bytes");
    return;
  }
  strlcpy(next.currency, cur.c_str(), sizeof(next.currency));
  printerSettings = next;
  saveSettings();
  deckPrinterSettingsChanged();
  sendJsonMessage(200, true, "Printer settings saved.");
}

// The card is mounted only at boot, so a change restarts.
static void handleSaveSd() {
  const bool on = server.hasArg("sdCard");
  if (on == dispSettings.sdCard) {
    sendJsonMessage(200, true, "No change.");
    return;
  }
  const char* user = nullptr;
  uint8_t pin = 0;
  if (on && ledSettings.enabled && boardSdPin(ledSettings.pin)) user = "status LED", pin = ledSettings.pin;
  else if (on && hapticSettings.enabled && boardSdPin(hapticSettings.pin))
    user = "vibration motor", pin = hapticSettings.pin;
  else if (on && tempHumSettings.enabled && boardSdPin(tempHumSettings.pin))
    user = "temperature/humidity sensor", pin = tempHumSettings.pin;
#if BOARD_HAS_ENCODER
  if (on && !user) {
    for (const EncoderSettings& s : encoderSettings) {
      if (!s.enabled) continue;
      for (uint8_t p : {s.pinA, s.pinB, s.pinKey})
        if (p && boardSdPin(p)) user = "rotary encoder", pin = p;
    }
  }
#endif
  if (user) {
    const String msg = String("The ") + user + " uses GPIO " + pin +
                       ", which the microSD card needs. Move or disable it first.";
    sendJsonMessage(400, false, msg.c_str());
    return;
  }
  dispSettings.sdCard = on;
  saveSettings();
  scheduleRestart(1000);
  sendJsonMessage(200, true, "Saved. Restarting...", true);
}

// The card is formatted at the next boot, before anything opens it.
static void handleSdFormat() {
  if (server.arg("confirmation") != "FORMAT") {
    sendJsonMessage(400, false, "Confirmation required.");
    return;
  }
  if (!dispSettings.sdCard) {
    sendJsonMessage(400, false, "Turn on Use the microSD card first.");
    return;
  }
  if (!deck::wallSdFormatRequest()) {
    sendJsonMessage(500, false, "Could not save the format request.");
    return;
  }
  scheduleRestart(1000);
  sendJsonMessage(200, true, "Formatting the card. Restarting...", true);
}

// Wallpapers page: gallery source, Daily download and Glass rotation.
static void handleSaveWallpapers() {
  int every = dispSettings.wallEvery, order = dispSettings.wallOrder;
  if (server.hasArg("wallEvery")) {
    const String value = server.arg("wallEvery");
    every = value.toInt();
    if (String(every) != value || !validWallEvery(every)) {
      sendJsonMessage(400, false, "invalid wallEvery");
      return;
    }
  }
  if (server.hasArg("wallOrder")) {
    const String value = server.arg("wallOrder");
    if (value != "0" && value != "1") {
      sendJsonMessage(400, false, "invalid wallOrder");
      return;
    }
    order = value.toInt();
  }
  if (server.hasArg("wallSource") && server.arg("wallSource") != "0" &&
      server.arg("wallSource") != "1" && server.arg("wallSource") != "2" && server.arg("wallSource") != "3") {
    sendJsonMessage(400, false, "invalid wallSource");
    return;
  }
  int dailyMax = dispSettings.dailyMax;
  if (server.hasArg("dailyMax")) {
    dailyMax = server.arg("dailyMax").toInt();
    if (!validDailyMax(dailyMax) || String(dailyMax) != server.arg("dailyMax")) {
      sendJsonMessage(400, false, "invalid dailyMax");
      return;
    }
  }
  if (server.hasArg("frameEvery")) {
    const int frameEvery = clampedArg("frameEvery", 5, 1, 30);
    if (!validFrameEvery(frameEvery)) {
      sendJsonMessage(400, false, "Invalid frame interval.");
      return;
    }
    presenceSettings.frameEvery = frameEvery;
    presenceSettings.frameClock = server.hasArg("frameClock");
    if (server.hasArg("frameCorner")) presenceSettings.frameCorner = (uint8_t)clampedArg("frameCorner", 0, 0, 3);
    if (server.hasArg("frameSize")) presenceSettings.frameLarge = server.arg("frameSize") == "1";
    // Disabled with the clock off, so not sent: keep it then.
    if (presenceSettings.frameClock) presenceSettings.frameWeather = server.hasArg("frameWeather");
    presenceSettings.frameAnim = server.hasArg("frameAnim");
    if (server.hasArg("frameSource")) presenceSettings.frameSource = (uint8_t)clampedArg("frameSource", 0, 0, 4);
  }
  if (dailyMax != dispSettings.dailyMax) deck::dailyLimitPicked();
  dispSettings.dailyMax = dailyMax;
  deck::wallInvalidateJobs();
  dispSettings.wallEvery = every;
  dispSettings.wallOrder = order;
  const uint8_t oldSource = deck::wallSource();
  const uint32_t oldPlan = dispSettings.dailyOrient << 8 | dispSettings.dailyCount;
  if (server.hasArg("wallSource")) dispSettings.wallSource = server.arg("wallSource").toInt();
  dispSettings.wallDaily = wallSourceDaily(dispSettings.wallSource);
  const bool oldFollow = dispSettings.wallFollow;
  if (server.hasArg("wallFollow")) dispSettings.wallFollow = server.arg("wallFollow") == "1";
  const uint32_t oldNight = dispSettings.nightWall | dispSettings.nightBy << 8 |
                            (uint32_t)dispSettings.nightFromMin << 9 | (uint32_t)dispSettings.nightToMin << 20;
  dispSettings.nightWall = (uint8_t)clampedArg("nightWall", dispSettings.nightWall, 0, 6);
  dispSettings.nightBy = (uint8_t)clampedArg("nightBy", dispSettings.nightBy, 0, 1);
  dispSettings.nightFromMin = minuteOfDayArg("nightFrom", dispSettings.nightFromMin);
  dispSettings.nightToMin = minuteOfDayArg("nightTo", dispSettings.nightToMin);
  dispSettings.dailyHour = (uint8_t)clampedArg("dailyHour", dispSettings.dailyHour, 0, 23);
  dispSettings.dailyOrient = (uint8_t)clampedArg("dailyOrient", dispSettings.dailyOrient, 0, 2);
  dispSettings.dailyCount = (uint8_t)clampedArg("dailyCount", dispSettings.dailyCount, 1, DAILY_MAX_COUNT);
  saveSettings();
  if (dispSettings.wallSource != oldSource) deck::wallSetSource(dispSettings.wallSource);
  // The picture on screen changes light now, not after 30 idle seconds.
  if (dispSettings.wallFollow != oldFollow)
    for (int p = 0; p < 2; p++) {
      const String name = deck::wallCurrent(p);
      if (deck::wallArtIndex(name) >= 0) deck::wallRequest(p, name);
    }
  if (oldNight != (dispSettings.nightWall | dispSettings.nightBy << 8 | (uint32_t)dispSettings.nightFromMin << 9 |
                   (uint32_t)dispSettings.nightToMin << 20))
    deck::wallNightChanged();
  // A new plan fetches again today instead of waiting for the hour.
  if (oldPlan != (uint32_t)(dispSettings.dailyOrient << 8 | dispSettings.dailyCount)) deck::dailyReplan();
  deckPresenceApply();
  sendJsonMessage(200, true, "Wallpaper settings applied.");
}

static void handleSaveDisplay() {
  deck::wallInvalidateJobs();
  const uint8_t oldRotation = dispSettings.rotation;
  const uint8_t oldTheme = dispSettings.theme;
  dispSettings.theme = (uint8_t)clampedArg("theme", dispSettings.theme, 0, 2);
  const uint32_t oldGlass = dispSettings.glassOn << 24 | dispSettings.glassTint << 16 |
                            dispSettings.glassBlur << 8 | dispSettings.glassDim;
  const bool oldAuto = dispSettings.glassAutoText;
  const uint8_t oldEdge = dispSettings.glassEdge, oldBend = dispSettings.glassBend;
  dispSettings.glassAutoText = server.hasArg("glassAutoText");
  dispSettings.glassTint = (uint8_t)clampedArg("glassTint", dispSettings.glassTint, 0, 90);
  dispSettings.glassBlur = (uint8_t)clampedArg("glassBlur", dispSettings.glassBlur, 0, 24);
  dispSettings.glassDim = (uint8_t)clampedArg("glassDim", dispSettings.glassDim, 0, 60);
  dispSettings.glassEdge = (uint8_t)clampedArg("glassEdge", dispSettings.glassEdge, 0, 1);
  dispSettings.glassBend = (uint8_t)clampedArg("glassBend", dispSettings.glassBend, 0, 44);
  dispSettings.glassOn = (uint8_t)clampedArg("glassOn", dispSettings.glassOn, 20, 100);
  const bool glassChanged = oldAuto != dispSettings.glassAutoText || oldEdge != dispSettings.glassEdge ||
                            (dispSettings.glassEdge && oldBend != dispSettings.glassBend) ||
                            oldGlass != (uint32_t)(dispSettings.glassOn << 24 | dispSettings.glassTint << 16 |
                                                   dispSettings.glassBlur << 8 | dispSettings.glassDim);
  dispSettings.rotation = (uint8_t)clampedArg("rotation", dispSettings.rotation, 0, 3);
  dispSettings.printerFx = server.hasArg("printerFx");
  dispSettings.tileFx = (uint8_t)clampedArg("tileFx", dispSettings.tileFx, 0, 5);
  dispSettings.fxTouch = (uint8_t)clampedArg("fxTouch", dispSettings.fxTouch, 0, 4);
  dispSettings.fxToggle = (uint8_t)clampedArg("fxToggle", dispSettings.fxToggle, 0, 5);
  dispSettings.fxPage = (uint8_t)clampedArg("fxPage", dispSettings.fxPage, 0, 5);
  dispSettings.fxCard = (uint8_t)clampedArg("fxCard", dispSettings.fxCard, 0, 3);
  advSettings.weather60 = server.hasArg("weather60");
  advSettings.charts60 = server.hasArg("charts60");
  advSettings.clock60 = server.hasArg("clock60");
  advSettings.smoothDisplay = server.hasArg("smoothDisplay");

  saveSettings();
  if (dispSettings.rotation != oldRotation || dispSettings.theme != oldTheme) applyDisplaySettings();
  else if (glassChanged) deckReloadWallpaper(false);
  sendJsonMessage(200, true, "Appearance settings applied.");
}

// PC page: the scales, warning and motion of the metric tiles.
static void handleSavePc() {
  dispSettings.tempScaleMax = (uint16_t)clampedArg("tempScale", dispSettings.tempScaleMax, 1, 500);
  dispSettings.powerScaleW = (uint16_t)clampedArg("powerScale", dispSettings.powerScaleW, 1, 65535);
  dispSettings.warnThresholdPct =
    (uint8_t)clampedArg("warnThreshold", dispSettings.warnThresholdPct, 0, 100);
  dispSettings.smoothCharts = server.hasArg("smoothCharts");
  saveSettings();
  sendJsonMessage(200, true, "PC settings applied.");
}

static void handleSaveClock() {
  if (server.hasArg("timeFormat")) netSettings.use24h = server.arg("timeFormat") != "12";
  if (server.hasArg("timezone"))
    strlcpy(netSettings.timezoneStr, server.arg("timezone").c_str(),
            sizeof(netSettings.timezoneStr));
  // Empty means never set: the portal would fill in the browser's.
  if (server.hasArg("timezone") && !netSettings.timezoneStr[0])
    strlcpy(netSettings.timezoneStr, "UTC0", sizeof(netSettings.timezoneStr));
  if (server.hasArg("timeSource"))
    timeSource = server.arg("timeSource") == "ha" ? TIME_SRC_HA : TIME_SRC_NTP;
  saveSettings();
  configureClock();
  refreshBacklightControl();
  sendJsonMessage(200, true, "Time settings applied.");
}

// POST /save/setup - the setup guide. Only the fields sent change:
// ha, pc, printers, speaker (0/1), volume, fx (animation set), language, hostname, done=1 (do not open the guide again).
static void handleSaveSetup() {
  char host[sizeof(netSettings.hostname)];
  strlcpy(host, netSettings.hostname, sizeof(host));
  if (server.hasArg("hostname")) {
    // sanitizeHostname falls back to the default name: refuse a name with nothing usable in it.
    const String want = server.arg("hostname");
    bool usable = false;
    for (size_t i = 0; i < want.length(); i++) usable |= isalnum((unsigned char)want[i]) != 0;
    if (!usable) {
      sendJsonMessage(400, false, "Use letters, digits and hyphens for the name.");
      return;
    }
    sanitizeHostname(want.c_str(), host, sizeof(host));
  }
  const bool renamed = strcmp(host, netSettings.hostname) != 0;
  if (server.hasArg("ha")) advSettings.featHa = server.arg("ha") == "1";
  if (server.hasArg("pc")) advSettings.featPc = server.arg("pc") == "1";
  if (server.hasArg("printers")) deckSetPrinters(server.arg("printers") == "1");
  if (server.hasArg("speaker")) audioSettings.enabled = server.arg("speaker") == "1";
  audioSettings.volume = (uint8_t)clampedArg("volume", audioSettings.volume, 0, 100);
  dispSettings.tileFx = (uint8_t)clampedArg("fx", dispSettings.tileFx, 0, 5);
  if (renamed) strlcpy(netSettings.hostname, host, sizeof(netSettings.hostname));
  saveSettings();
  if (server.hasArg("speaker")) audioInit();
  if (server.hasArg("language")) deckSetLanguage(server.arg("language").c_str());
  if (server.arg("done") == "1") setupDone();
  JsonDocument doc;
  doc["success"] = true;
  doc["hostname"] = netSettings.hostname;
  sendJson(doc);
  if (!renamed) return;
  deckHostnameChanged();
  mdnsRestart();
}

static void handleFactoryReset() {
  if (server.arg("confirmation") != "RESET") {
    sendJsonMessage(400, false, "Type RESET to confirm the factory reset.");
    return;
  }
  // The icon font stays: a public download, not a setting.
  if (!factoryResetSettings() || !deck::deckFsWipe(deck::iconsPath())) {
    sendJsonMessage(500, false, "Could not erase the stored configuration.");
    return;
  }
  sendJsonMessage(200, true,
                  "Factory reset complete. Restarting in setup mode.", true);
  scheduleRestart(1800, true);
}

static void handleSaveNetwork() {
  String ssid = server.arg("ssid");
  ssid.trim();
  if (ssid.length() == 0 || ssid.length() > 32) {
    sendJsonMessage(400, false, "WiFi network name must be 1 to 32 characters.");
    return;
  }

  NetworkSettings next = netSettings;
  next.useDHCP = server.arg("ipMode") != "static";
  next.mdnsEnabled = server.hasArg("mdns");
  next.showIPAtStartup = server.hasArg("showIp");
  if (server.hasArg("hostname"))
    sanitizeHostname(server.arg("hostname").c_str(), next.hostname, sizeof(next.hostname));

  if (!next.useDHCP) {
    String ip = server.arg("staticIp"); ip.trim();
    String gateway = server.arg("gateway"); gateway.trim();
    String subnet = server.arg("subnet"); subnet.trim();
    String dns = server.arg("dns"); dns.trim();
    if (!validIp(ip) || !validIp(gateway) || !validIp(subnet) || !validIp(dns, true)) {
      sendJsonMessage(400, false, "Enter valid IPv4 values for the static network configuration.");
      return;
    }
    strlcpy(next.staticIP, ip.c_str(), sizeof(next.staticIP));
    strlcpy(next.gateway, gateway.c_str(), sizeof(next.gateway));
    strlcpy(next.subnet, subnet.c_str(), sizeof(next.subnet));
    strlcpy(next.dns, dns.c_str(), sizeof(next.dns));
  }

  strlcpy(wifiSSID, ssid.c_str(), sizeof(wifiSSID));
  if (server.hasArg("pass") && server.arg("pass").length() > 0)
    strlcpy(wifiPass, server.arg("pass").c_str(), sizeof(wifiPass));
  netSettings = next;
  saveSettings();
  sendJsonMessage(200, true, "Network settings saved. Device is restarting.", true);
  scheduleRestart(1500);
}

static void handleSaveWifiLegacy() {
  String ssid = server.arg("ssid");
  ssid.trim();
  if (ssid.length() == 0 || ssid.length() > 32) {
    sendJsonMessage(400, false, "WiFi network name must be 1 to 32 characters.");
    return;
  }
  strlcpy(wifiSSID, ssid.c_str(), sizeof(wifiSSID));
  if (server.hasArg("pass") && server.arg("pass").length() > 0)
    strlcpy(wifiPass, server.arg("pass").c_str(), sizeof(wifiPass));
  saveSettings();
  sendJsonMessage(200, true, "WiFi settings saved. Device is restarting.", true);
  scheduleRestart(1500);
}

// Post-mortem breadcrumb for the silent-hang investigation: after the task
// watchdog (see main.cpp) fires, the next boot reports "task_wdt"/"panic"
// here, distinguishing a wedged loop task from a plain power cycle.
static const char* resetReasonName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "poweron";
    case ESP_RST_EXT:      return "external";
    case ESP_RST_SW:       return "software";
    case ESP_RST_PANIC:    return "panic";
    case ESP_RST_INT_WDT:  return "int_wdt";
    case ESP_RST_TASK_WDT: return "task_wdt";
    case ESP_RST_WDT:      return "wdt";
    case ESP_RST_DEEPSLEEP: return "deepsleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO:     return "sdio";
    default:               return "unknown";
  }
}

static const char* screenName(ScreenState s) {
  switch (s) {
    case SCREEN_SPLASH:          return "splash";
    case SCREEN_AP_MODE:         return "wifi_setup";
    case SCREEN_CONNECTING_WIFI: return "connecting";
    case SCREEN_WIFI_CONNECTED:  return "connected";
    case SCREEN_OTA_UPDATE:      return "ota";
    default:                     return "deck";
  }
}

static String coprocError;  // last failed update of the WiFi chip

static const char* const FW_PENDING = "This version is new on the deck. Try again when it has run for a minute.";

// POST /api/coprocessor/update - write the built-in firmware to the WiFi chip.
static void handleCoprocUpdate() {
  if (fwPending() || !coprocOutdated() || deck::dailyRunning()) {
    sendJsonMessage(409, false, fwPending() ? FW_PENDING
                                : coprocOutdated() ? "Pictures are being downloaded, try again in a minute"
                                                   : "The WiFi chip is up to date");
    return;
  }
  coprocRequest();
  sendJsonMessage(200, true, "Updating the WiFi chip. The deck shows the progress and restarts when it is done.");
}

static void handleApiStatus() {
  JsonDocument doc;
  doc["product"] = PRODUCT_NAME;
  doc["version"] = FW_VERSION;
  doc["board"]   = BOARD_VARIANT;
  doc["ip"]      = WiFi.localIP().toString();
  doc["screen"]  = screenName(getScreenState());
#if defined(BOARD_WIFI_ESP_HOSTED)
  // The WiFi co-processor's firmware against the one this build expects.
  if (hostedIsInitialized()) {
    String have, want;
    coprocVersions(have, want);
    JsonObject co = doc["coprocessor"].to<JsonObject>();
    co["firmware"] = have;
    co["expected"] = want;
    co["outdated"] = coprocOutdated();
    co["error"] = coprocError;
  }
#endif
  const PcSource* pc0 = pcSource("");
  doc["pc_online"] = pcAnyOnline();
  doc["pc_status"] = pc0 ? pc0->data.status : PC_STATUS_OK;
  doc["pcs_online"] = pcOnlineCount();
  doc["ha_link"] = deck::haLinkName(deck::haLink());
  doc["backlight"] = currentBacklightLevel();
  doc["night_active"] = nightBrightnessActive();
  doc["night_wake"] = nightWakeActive();
  doc["time_valid"] = backlightTimeValid();
  doc["time_source"] = timeSource == TIME_SRC_HA ? "ha" : "ntp";
  if (timeSource == TIME_SRC_HA) {
    const time_t synced = deck::haTimeSyncedAt();
    doc["time_ha_age"] = synced ? (long)(time(nullptr) - synced) : -1;  // s, -1 = not yet
    const String err = deck::haTimeError();
    if (err.length()) doc["time_ha_error"] = err;
  }
  doc["manual_display_off"] = manualDisplayOff();
  deckPresenceJson(doc["presence"].to<JsonObject>());
  mqttStatusJson(doc["mqtt"].to<JsonObject>());
  doc["led_enabled"] = ledSettings.enabled != 0;
  doc["led_pin_valid"] = ledPinValid();
  doc["led_duty"] = ledCurrentDuty();
  doc["led_night"] = ledNightActive();
  doc["led_ha"] = ledHaLevel();  // -1 not linked, -2 on at the local level
#if BOARD_HAS_ENCODER
  JsonArray encoders = doc["encoders"].to<JsonArray>();
  for (size_t i = 0; i < ENCODER_COUNT; i++) {
    int count;
    bool key;
    encoderStatus(i, count, key);
    JsonObject item = encoders.add<JsonObject>();
    item["count"] = count;
    item["key"] = key;
  }
#else
  doc["encoders"].to<JsonArray>();
#endif
  doc["free_heap"]    = ESP.getFreeHeap();
  doc["max_block"]    = ESP.getMaxAllocHeap();
  doc["internal_free"] = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  doc["psram_free"]   = ESP.getFreePsram();
  doc["reset_reason"] = resetReasonName();
  doc["last_crash"] = lastCrash();
  doc["wifi_disconnects"]     = wifiDisconnectCount();
  doc["wifi_last_disc_reason"] = wifiLastDisconnectReason();
  doc["metric_count"] = pc0 ? pc0->data.count : 0;
  doc["timestamp"] = pc0 ? pc0->data.timestamp : "";
  doc["hostname"] = mdnsHostname();
  doc["rssi"] = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0;
  doc["uptime_seconds"] = millis() / 1000UL;
  doc["ap_mode"] = isAPMode();
  sendJson(doc);
}

// ---------------------------------------------------------------------------
//  Live frame (GET /screen_live.bmp)
//  Copies the latest LVGL frame with the encoder popups sampled at capture time;
//  a core 0 task sends it, so the deck keeps drawing during the transfer.
// ---------------------------------------------------------------------------
struct Screenshot {
  static constexpr int STRIP_ROWS = 40;  // small blocks survive PSRAM fragmentation
  static constexpr int SEND_ROWS = 8;    // one row per write costs a round trip each
  static constexpr int MAX_STRIPS = 32;  // 1280 rows, more than any panel has
  WiFiClient client;
  uint16_t* strips[MAX_STRIPS] = {};
  uint8_t* out = nullptr;  // SEND_ROWS rows as BMP bytes
  int w = 0, h = 0;

  uint16_t* row(int y) const { return strips[y / STRIP_ROWS] + (size_t)(y % STRIP_ROWS) * w; }
  void release() {
    for (uint16_t*& strip : strips) {
      heap_caps_free(strip);
      strip = nullptr;
    }
    heap_caps_free(out);
    out = nullptr;
    client = WiFiClient();
  }
};
static Screenshot shot;                     // the task owns it while shotBusy
static std::atomic<bool> shotBusy{false};
static TaskHandle_t shotTask = nullptr;

// client.write() waits up to 10 s without progress and has no limit with a little of it.
// Gives up after stallMs without a byte, or at totalMs from startMs.
static bool sockWrite(int fd, const uint8_t* data, size_t len, uint32_t startMs, uint32_t stallMs, uint32_t totalMs) {
  uint32_t progressMs = millis();
  while (len) {
    const int sent = lwip_send(fd, data, len, MSG_DONTWAIT);
    const uint32_t now = millis();
    if (sent > 0) {
      data += sent;
      len -= sent;
      progressMs = now;
    } else if (sent == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != ENOMEM)) {
      return false;
    } else {
      delay(2);
    }
    if (now - progressMs > stallMs || now - startMs > totalMs) return false;
    if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();  // the loop task, not the screenshot one
  }
  return true;
}

// A reader that stopped must not hold the only screenshot slot.
static bool shotWrite(const uint8_t* data, size_t len, uint32_t startMs) {
  return sockWrite(shot.client.fd(), data, len, startMs, 4000, 30000);
}

static bool sendShot() {
  const uint32_t startMs = millis();
  const int w = shot.w;
  uint8_t* const out = shot.out;
  uint8_t* p = out;
  for (int y = shot.h - 1; y >= 0; y--) {
    const uint16_t* src = shot.row(y);
    for (int x = 0; x < w; x++) {
      const uint16_t c = src[x];
      *p++ = (uint8_t)(((c & 0x1F) * 255) / 31);
      *p++ = (uint8_t)((((c >> 5) & 0x3F) * 255) / 63);
      *p++ = (uint8_t)((((c >> 11) & 0x1F) * 255) / 31);
    }
    if (y % Screenshot::SEND_ROWS) continue;
    if (!shotWrite(out, p - out, startMs)) return false;
    p = out;
  }
  return true;
}

static void screenshotTask(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (!sendShot()) shot.client.stop();
    shot.release();
    shotBusy = false;
  }
}

static bool captureShot(const uint16_t* fb) {
  shot.w = deck::logicalW();
  shot.h = deck::logicalH();
  if (shot.h > Screenshot::MAX_STRIPS * Screenshot::STRIP_ROWS) return false;
  shot.out = (uint8_t*)heap_caps_malloc((size_t)shot.w * 3 * Screenshot::SEND_ROWS, MALLOC_CAP_SPIRAM);
  if (!shot.out) return false;
  const size_t rowBytes = (size_t)shot.w * sizeof(uint16_t);
  deck::PanelOverlayCapture capture;
  const bool overlay = deck::panelOverlayCapture(capture);
  for (int y = 0; y < shot.h; y += Screenshot::STRIP_ROWS) {
    const int rows = min(Screenshot::STRIP_ROWS, shot.h - y);
    uint16_t* strip = (uint16_t*)heap_caps_malloc(rowBytes * rows, MALLOC_CAP_SPIRAM);
    if (!strip) return false;
    shot.strips[y / Screenshot::STRIP_ROWS] = strip;
    memcpy(strip, fb + (size_t)y * shot.w, rowBytes * rows);
    for (int i = 0; overlay && i < rows; i++)
      deck::panelOverlayCaptureRow(capture, strip + (size_t)i * shot.w, y + i, shot.w);
  }
  return true;
}

static void handleLiveScreenshot() {
  String name, code;
  if (pcPairPending(name, code) && code.length()) {  // the code must stay on the glass
    sendJsonMessage(409, false, "Pairing in progress");
    return;
  }
  const uint16_t* fb = deck::panelLatestLvFrame();
  if (!fb) {
    server.send(503, "text/plain", "No frame yet");
    return;
  }
  // The last picture's reader can be back before the task has cleaned up.
  for (int i = 0; shotBusy && i < 20; i++) delay(1);
  if (shotBusy) {
    server.send(503, "text/plain", "Another screenshot is being sent");
    return;
  }
  if (!shotTask && xTaskCreatePinnedToCoreWithCaps(screenshotTask, "web_shot", 4096, nullptr, 1, &shotTask, 0,
                                                   MALLOC_CAP_SPIRAM) != pdPASS) {
    shotTask = nullptr;
    server.send(503, "text/plain", "Not enough RAM for a screenshot");
    return;
  }
  bool captured = captureShot(fb);
  if (!captured) {
    shot.release();
    captured = deckFreeFarPageImage() && captureShot(fb);
  }
  if (!captured) {
    shot.release();
    server.send(503, "text/plain", "Not enough RAM for a screenshot");
    return;
  }
  const uint32_t imgBytes = (uint32_t)shot.w * 3 * (uint32_t)shot.h;
  const uint32_t fileBytes = 54 + imgBytes;
  uint8_t hdr[54] = {0};
  hdr[0] = 'B'; hdr[1] = 'M';
  hdr[2] = fileBytes & 0xFF; hdr[3] = (fileBytes >> 8) & 0xFF;
  hdr[4] = (fileBytes >> 16) & 0xFF; hdr[5] = (fileBytes >> 24) & 0xFF;
  hdr[10] = 54;
  hdr[14] = 40;
  hdr[18] = shot.w & 0xFF; hdr[19] = (shot.w >> 8) & 0xFF;
  hdr[22] = shot.h & 0xFF; hdr[23] = (shot.h >> 8) & 0xFF;
  hdr[26] = 1;
  hdr[28] = 24;
  hdr[34] = imgBytes & 0xFF; hdr[35] = (imgBytes >> 8) & 0xFF;
  hdr[36] = (imgBytes >> 16) & 0xFF; hdr[37] = (imgBytes >> 24) & 0xFF;
  server.setContentLength(fileBytes);
  server.send(200, "image/bmp", "");
  shot.client = server.client();
  if (!writeClientAll(shot.client, hdr, sizeof(hdr))) {
    shot.client.stop();
    shot.release();
    return;
  }
  shotBusy = true;
  xTaskNotifyGive(shotTask);
}

// POST /api/deck/swipe?dir=1|-1[&axis=v] - bench hook, one full page slide.
// POST /api/deck/demo[?fx=set] - plays the animations on the page shown.
static void handleDeckDemo() {
  const bool ok = deckDemoFx((int)clampedArg("fx", -1, 0, 5));
  sendJsonMessage(ok ? 200 : 409, ok, ok ? "Playing" : "Close what is open on the deck's screen first, then try again.");
}

static void handleDeckSwipe() {
  const int dir = server.hasArg("dir") ? server.arg("dir").toInt() : 1;
  const bool ok = deckTestSwipe(dir, server.arg("axis") == "v");
  sendJsonMessage(ok ? 200 : 409, ok, ok ? "Swipe started" : "Swipe not possible now");
}

// --- Deck page and its API ----------------------------------------------------
// The Deck section of the portal; loaded by portal.js only when /api/config
// reports "deck". no-cache so a firmware update is picked up at once.
static void handleDeckJs() {
  streamAsset(WEB_DECK_JS, sizeof(WEB_DECK_JS), "application/javascript", "no-cache", true);
}

// Old address of the separate Deck page: the section now lives in the portal.
static void handleDeckPage() {
  server.sendHeader("Location", "/");
  server.send(302, "text/plain", "");
}

// GET /api/deck -> {"source": "...", "deck": <deck.json>}
static void handleDeckGet() {
  deckClockStyleFlush();
  String text;
  deck::deckConfigText(text);
  String out;
  out.reserve(text.length() + 48);
  out += "{\"source\":\"";
  out += "device";
  out += "\",\"header\":";
  out += deckHeaderVisible() ? "true" : "false";
  out += ",\"deck\":";
  out += text;
  out += "}";
  server.send(200, "application/json", out);
}

// POST /api/deck (JSON body) - validate, store, rebuild the pages.
static void handleDeckPost() {
  String err;
  if (!server.hasArg("plain")) {
    sendJsonMessage(400, false, "Empty body");
    return;
  }
  if (!deckApplyConfig(server.arg("plain"), err)) {
    sendJsonMessage(400, false, err.c_str());
    return;
  }
  sendJsonMessage(200, true, "Deck saved");
}

// GET /api/printers - printer config and live status, never the secrets.
static void handlePrintersGet() { server.send(200, "application/json", deckPrintersJson()); }

// GET /api/printers/ha - Bambu printers in Home Assistant's integration.
static void handlePrintersHa() {
  String json, err;
  if (!deck::printersHaFind(json, err)) {
    sendJsonMessage(502, false, ("Home Assistant: " + err).c_str());
    return;
  }
  server.send(200, "application/json", json);
}

// POST /api/printers/secret (id, serial, code) - an empty field keeps the stored one.
static void handlePrinterSecret() {
  const String id = server.arg("id");
  if (!id.length() || !deck::printerSecretSet(id, server.arg("serial"), server.arg("code"))) {
    sendJsonMessage(400, false, "Could not store the printer credentials");
    return;
  }
  deckPrintersReapply();
  sendJsonMessage(200, true, "Stored");
}

// GET /api/ha/status - never includes the token.
static void handleHaStatus() {
  JsonDocument doc;
  doc["url"] = deck::haUrl();
  doc["has_token"] = deck::haHasToken();
  doc["link"] = deck::haLinkName(deck::haLink());
  doc["error"] = deck::haLastError();
  doc["version"] = deck::haServerVersion();
  sendJson(doc);
}

// POST /api/ha/config (url, token) - an empty token keeps the stored one.
static void handleHaConfig() {
  const String url = server.arg("url");
  if (!url.length()) {
    sendJsonMessage(400, false, "Address is required");
    return;
  }
  deck::haSetCredentials(url, server.arg("token"));
  sendJsonMessage(200, true, "Saved, connecting");
}

static void handleHaForget() {
  deck::haClearCredentials();
  sendJsonMessage(200, true, "Removed");
}

// GET /api/ha/home - Home Assistant's home zone, for the weather place: {"lat","lon","name"}.
static void handleHaHome() {
  HTTPClient http;
  String err;
  if (!deck::haOpenRest(http, "/api/states/zone.home", err)) {
    sendJsonMessage(503, false, err.c_str());
    return;
  }
  http.setTimeout(3000);  // the loop waits for it
  http.setConnectTimeout(3000);
  const int code = http.GET();
  JsonDocument filter, doc;
  filter["attributes"]["latitude"] = true;
  filter["attributes"]["longitude"] = true;
  filter["attributes"]["friendly_name"] = true;
  const bool parsed = code == 200 && !deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  JsonVariantConst a = doc["attributes"];
  const float lat = a["latitude"] | NAN, lon = a["longitude"] | NAN;
  if (!parsed || !(fabsf(lat) <= 90) || !(fabsf(lon) <= 180)) {
    sendJsonMessage(502, false, code == 200 ? "Home Assistant has no home location" : "Home Assistant did not answer");
    return;
  }
  JsonDocument out;
  out["lat"] = lat;
  out["lon"] = lon;
  out["name"] = a["friendly_name"] | "";
  sendJson(out);
}

// GET /api/deck/weather - where the weather comes from and how the last fetch went.
static void handleWeatherStatus() {
  char entity[deck::HA_RAW_ID], err[96];
  deck::weatherEntity(entity, sizeof(entity));
  deck::weatherError(err, sizeof(err));
  deck::WeatherData d;
  deck::weatherGet(d);
  JsonDocument doc;
  doc["source"] = entity[0] ? "ha" : "open-meteo";
  doc["entity"] = entity;
  doc["ok"] = d.valid && !err[0];
  doc["age"] = d.valid ? (int32_t)((millis() - d.fetchedMs) / 1000) : -1;
  doc["error"] = err;
  sendJson(doc);
}

// streamFile() for big files: a slow link takes longer than the task watchdog waits.
static void sendFile(File& f, const char* type) {
  uint8_t small[512];
  uint8_t* big = (uint8_t*)heap_caps_malloc(8192, MALLOC_CAP_SPIRAM);
  uint8_t* buf = big ? big : small;
  const size_t chunk = big ? 8192 : sizeof(small);
  size_t left = f.size();
  server.setContentLength(left);
  server.send(200, type, "");
  NetworkClient client = server.client();
  const uint32_t startMs = millis();
  while (left) {
    const size_t n = f.read(buf, min(left, chunk));
    if (!n || n > chunk || !sockWrite(client.fd(), buf, n, startMs, 10000, 120000)) break;
    left -= n;
  }
  heap_caps_free(big);
  if (left) client.stop();  // the reader must not take it for the whole file
}

// GET /api/ha/entities[?refresh=1] - picker list, cached on flash.
static void handleHaEntities() {
  String err;
  if (server.arg("refresh") == "1" && !deck::haRefreshEntityList(err)) {
    sendJsonMessage(502, false, err.c_str());
    return;
  }
  if (deck::deckFsReady() && LittleFS.exists(deck::haEntityListPath())) {
    // Straight from flash: loading 160 KB into a String first took seconds.
    File f = LittleFS.open(deck::haEntityListPath(), "r");
    if (f) {
      f.setBufferSize(8192);  // over 4 KB: malloc puts it in PSRAM
      sendFile(f, "application/json");
      f.close();
      return;
    }
  }
  // Nothing fetched yet: the portal offers the update button.
  server.send(200, "application/json", "{\"updated\":0,\"count\":0,\"entities\":[]}");
}

// WebServer hands a non-form POST body to a route's upload callback too, where
// server.upload() is a null reference: upload callbacks bail out on those.
static bool multipartRequest() { return server.header("Content-Type").startsWith("multipart/form-data"); }

// --- Icon font (MDI TTF on LittleFS) ------------------------------------------
static const char* const ICONS_UPLOAD = "/mdi.ttf.up";
static File iconUpload;
static String iconError;

// GET /api/deck/icons -> {"loaded", "count", "size"}
static void handleIconsStatus() {
  JsonDocument doc;
  doc["loaded"] = deck::iconsReady();
  doc["count"] = deck::iconsCount();
  doc["size"] = deck::iconsFileSize();
  sendJson(doc);
}

// GET /mdi.ttf - the loaded font for the portal's icon picker.
// The portal adds ?v=<size> so a new font gets a new URL.
static void handleIconsFont() {
  File f = deck::iconsReady() ? LittleFS.open(deck::iconsPath(), "r") : File();
  if (!f) {
    server.send(404, "text/plain", "No icon font");
    return;
  }
  server.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
  sendFile(f, "font/ttf");
  f.close();
}

// POST /api/deck/icons (multipart "font") - store, then load on finish.
static void handleIconsUpload() {
  if (!multipartRequest()) return;
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    iconError = "";
    if (!deck::deckFsReady()) {
      iconError = "file system not available";
      return;
    }
    LittleFS.remove(ICONS_UPLOAD);
    // Old font plus new one may not both fit; the pages read the old one, so
    // they lose their icons until the new font is in.
    if (LittleFS.totalBytes() - LittleFS.usedBytes() < 2 * 1024 * 1024) {
      deckReleaseIcons();
      LittleFS.remove(deck::iconsPath());
    }
    iconUpload = LittleFS.open(ICONS_UPLOAD, "w");
    if (!iconUpload) iconError = "cannot create the file";
  } else if (up.status == UPLOAD_FILE_WRITE) {
    esp_task_wdt_reset();  // one handleClient() pass for the whole upload
    if (iconUpload && iconUpload.write(up.buf, up.currentSize) != up.currentSize) {
      iconError = "flash full";
      iconUpload.close();
    }
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    if (iconUpload) iconUpload.close();
    if (up.status == UPLOAD_FILE_ABORTED) iconError = "upload aborted";
  }
}

static void handleIconsFinish() {
  String err = iconError;
  if (!err.length() && !deckInstallIcons(ICONS_UPLOAD, err) && !err.length()) err = "install failed";
  if (iconError.length()) LittleFS.remove(ICONS_UPLOAD);
  iconError = "";
  if (err.length()) {
    sendJsonMessage(400, false, err.c_str());
    return;
  }
  handleIconsStatus();
}

// --- Tweenicons pack (animated icons on LittleFS) -------------------------------
static const char* const TWEEN_UPLOAD = "/tweenicons.pack.up";
static File tweenUpload;
static String tweenError;
static bool tweenUploaded = false;  // a whole "pack" part arrived in this request
static size_t tweenBytes = 0;
static size_t tweenRoom = 0;       // free flash when the upload began
static unsigned tweenParts = 0;    // file parts of this request
static bool tweenDropped = false;  // the old pack made room for this upload

static void tweenUploadCleanup() {
  if (tweenUpload) tweenUpload.close();
  LittleFS.remove(TWEEN_UPLOAD);
  tweenError = "";
  tweenUploaded = false;
  tweenDropped = false;
  tweenParts = 0;
}

// GET /api/deck/tweenicons -> {"loaded", "count", "unpacked", "size", "version", "renders",
// "renderAvgUs", "renderMaxUs", "motion"}. Render numbers count since the last call;
// motion = the mode of a deck that sets none.
static void handleTweenStatus() {
  JsonDocument doc;
  doc["loaded"] = deck::tweenCount() > 0;
  doc["count"] = deck::tweenCount();
  doc["unpacked"] = deck::tweenLoaded();
  doc["size"] = deck::tweenFileSize();
  doc["version"] = String(deck::tweenVersion(), HEX);
  uint32_t renders, avgUs, maxUs;
  deck::tweenStats(renders, avgUs, maxUs);
  doc["renders"] = renders;
  doc["renderAvgUs"] = avgUs;
  doc["renderMaxUs"] = maxUs;
  doc["motion"] = deck::ICON_MOTION_BOARD == deck::MOTION_ONCE ? "once" : "continuous";
  sendJson(doc);
}

// GET /tweenicons.pack - the pack in use, for the portal's pictures; ?v=<version> as for the font.
static void handleTweenPack() {
  File f = deck::tweenCount() ? LittleFS.open(deck::tweenPath(), "r") : File();
  if (!f) {
    server.send(404, "text/plain", "No Tweenicons pack");
    return;
  }
  server.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
  sendFile(f, "application/octet-stream");
  f.close();
}

// Old and new pack may not both fit (3.5 MB on the S3). The old one goes when the flash is about
// to run out, not before, and only if the new one fits then.
static bool tweenMakeRoom() {
  constexpr size_t RESERVE = 32 * 1024;  // file system blocks and the deck's own files
  if (tweenBytes + RESERVE <= tweenRoom) return true;
  if (tweenDropped || !LittleFS.exists(deck::tweenPath())) return false;
  File old = LittleFS.open(deck::tweenPath(), "r");
  const size_t room = tweenRoom + (old ? old.size() : 0);
  if (old) old.close();
  if (server.clientContentLength() + RESERVE > room || !deckDropTween()) return false;
  tweenRoom = room;
  tweenDropped = true;
  return true;
}

// POST /api/deck/tweenicons (multipart "pack") - store, then load on finish.
static void handleTweenUpload() {
  if (!multipartRequest()) return;
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (tweenParts++ || up.name != "pack") {
      if (!tweenError.length()) tweenError = "expected one file named pack";
      return;
    }
    tweenBytes = 0;
    if (!deck::deckFsReady()) {
      tweenError = "file system not available";
      return;
    }
    LittleFS.remove(TWEEN_UPLOAD);
    tweenRoom = LittleFS.totalBytes() - LittleFS.usedBytes();
    tweenUpload = LittleFS.open(TWEEN_UPLOAD, "w");
    if (!tweenUpload) tweenError = "cannot create the file";
  } else if (up.status == UPLOAD_FILE_WRITE) {
    esp_task_wdt_reset();
    if (!tweenUpload) return;
    tweenBytes += up.currentSize;
    if (tweenBytes > deck::TWEEN_MAX_BYTES) tweenError = "pack too large (max 2 MB)";
    else if (!tweenMakeRoom()) tweenError = "no room for the pack (or a page is being edited on the device)";
    else if (tweenUpload.write(up.buf, up.currentSize) != up.currentSize) tweenError = "flash full";
    if (tweenError.length()) tweenUpload.close();
  } else if (up.status == UPLOAD_FILE_END) {
    if (tweenUpload) {
      tweenUpload.close();
      tweenUploaded = true;
    }
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    // The finish handler does not run for an aborted request.
    tweenUploadCleanup();
  }
}

static void handleTweenFinish() {
  String err = tweenError;
  if (!err.length() && !tweenUploaded) err = "expected a file named pack";
  if (err.length()) LittleFS.remove(TWEEN_UPLOAD);
  else deckInstallTween(TWEEN_UPLOAD, err);
  if (err.length() && tweenDropped) err += " (the old pack was removed to make room)";
  tweenUploadCleanup();
  if (err.length()) {
    sendJsonMessage(400, false, err.c_str());
    return;
  }
  handleTweenStatus();
}

// --- Brand icons (CFF font and sorted names on microSD) -------------------------
static const char* const BRAND_FONT_UPLOAD = "/touchdeck/icons/cbi.otf.up";
static const char* const BRAND_NAMES_UPLOAD = "/touchdeck/icons/cbi.names.up";
static File brandUpload;
static String brandError;
static unsigned brandParts = 0, brandSeen = 0, brandComplete = 0, brandPart = 0;
static size_t brandBytes = 0;

static void handleBrandStatus() {
  JsonDocument doc;
  doc["sd"] = deck::wallOnSd();
  doc["loaded"] = deck::brandReady();
  doc["count"] = deck::brandCount();
  doc["size"] = deck::brandFileSize();
  doc["version"] = deck::brandVersion();
  sendJson(doc);
}

static void handleBrandFile(bool font) {
  File f = deck::wallOnSd() && deck::brandReady()
               ? deck::wallFs().open(font ? deck::brandFontPath() : deck::brandNamesPath(), "r") : File();
  if (!f) { server.send(404, "text/plain", "No brand icons"); return; }
  f.setBufferSize(128);
  server.sendHeader("Cache-Control", "public, max-age=31536000, immutable");
  sendFile(f, font ? "font/otf" : "text/plain");
  f.close();
}

static void brandUploadCleanup() {
  if (brandUpload) brandUpload.close();
  if (deck::wallOnSd()) {
    deck::wallFs().remove(BRAND_FONT_UPLOAD);
    deck::wallFs().remove(BRAND_NAMES_UPLOAD);
  }
  brandParts = brandSeen = brandComplete = brandPart = 0;
  brandBytes = 0;
  brandError = "";
}

static void handleBrandUpload() {
  if (!multipartRequest()) return;
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (brandParts == 0) {
      brandUploadCleanup();
      if (!deck::wallOnSd()) brandError = "brand icons need a microSD card";
      else {
        deck::wallFs().mkdir("/touchdeck");
        deck::wallFs().mkdir("/touchdeck/icons");
      }
    }
    brandParts++;
    brandPart = up.name == "font" ? 1 : up.name == "names" ? 2 : 0;
    brandBytes = 0;
    if (!brandPart || (brandSeen & brandPart) || brandParts > 2)
      brandError = "expected one font file and one names file";
    brandSeen |= brandPart;
    if (brandError.length()) return;
    brandUpload = deck::wallFs().open(brandPart == 1 ? BRAND_FONT_UPLOAD : BRAND_NAMES_UPLOAD, "w");
    if (brandUpload) brandUpload.setBufferSize(128);
    else brandError = "cannot create brand upload file";
  } else if (up.status == UPLOAD_FILE_WRITE) {
    esp_task_wdt_reset();
    if (brandError.length()) return;
    const size_t limit = brandPart == 1 ? deck::BRAND_MAX_FILE : deck::BRAND_MAX_NAMES;
    if (up.currentSize > limit - brandBytes) brandError = "brand file too big";
    else if (!brandUpload || brandUpload.write(up.buf, up.currentSize) != up.currentSize)
      brandError = "cannot write brand file (card full or unavailable)";
    else brandBytes += up.currentSize;
    if (brandError.length() && brandUpload) brandUpload.close();
  } else if (up.status == UPLOAD_FILE_END) {
    if (brandUpload) brandUpload.close();
    if (!brandBytes || brandBytes != up.totalSize) brandError = "incomplete brand upload";
    if (!brandError.length()) brandComplete |= brandPart;
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    brandUploadCleanup();
  }
}

static void handleBrandFinish() {
  String err = brandError;
  if (!deck::wallOnSd()) err = "brand icons need a microSD card";
  if (!err.length() && (!multipartRequest() || brandParts != 2 || brandComplete != 3))
    err = "expected one complete font file and one complete names file";
  if (!err.length() && !deckInstallBrand(BRAND_FONT_UPLOAD, BRAND_NAMES_UPLOAD, err) && !err.length())
    err = "brand install failed";
  brandUploadCleanup();
  if (err.length()) { sendJsonMessage(400, false, err.c_str()); return; }
  handleBrandStatus();
}

static void handleBrandRemove() {
  String err;
  if (!deckRemoveBrand(err)) { sendJsonMessage(400, false, err.c_str()); return; }
  handleBrandStatus();
}

// --- Glass wallpaper galleries -----------------------------------------------
static const char* wallUploadPath() { return deck::wallTemp(false); }
static File wallUpload;
static String wallError;
static size_t wallBytes;
static unsigned wallParts;
static bool wallComplete;

static const char* wallFile(bool portrait) { return deck::wallPath(deck::screenW(portrait), deck::screenH(portrait)); }

static bool wallOrientation(bool& portrait) {
  const String o = server.arg("o");
  if (o != "l" && o != "p") {
    sendJsonMessage(400, false, "invalid orientation");
    return false;
  }
  portrait = o == "p";
  return true;
}

static void handleWallStatus() {
  JsonDocument doc;
  const bool fs = deck::deckFsReady();
  doc["landscape"] = fs && LittleFS.exists(wallFile(false));
  doc["portrait"] = fs && LittleFS.exists(wallFile(true));
  sendJson(doc);
}

static bool wallApiDaily() {
  return server.hasArg("gallery") ? server.arg("gallery") == "d" : deck::wallSource() == 1;
}

static String wallApiRef(const String& name) {
  return deck::wallValidName(name) ? String(wallApiDaily() ? "d/" : "m/") + name : name;
}

static void handleWallsStatus() {
  bool p;
  if (!wallOrientation(p)) return;
  if (server.hasArg("gallery") && server.arg("gallery") != "m" && server.arg("gallery") != "d" &&
      server.arg("gallery") != "b") {
    sendJsonMessage(400, false, "invalid gallery");
    return;
  }
  const bool daily = wallApiDaily();
  const bool art = server.hasArg("gallery") ? server.arg("gallery") == "b" : deck::wallSource() == 3;
  const size_t offset = std::max<long>(0, server.arg("offset").toInt());
  const size_t limit = server.hasArg("limit") ? constrain(server.arg("limit").toInt(), 1, 96) : 24;
  auto all = art ? deck::wallArtFiles() : deck::wallListDir(deck::wallDir(p, daily));
  JsonDocument doc(psramJson());
  JsonArray files = doc["files"].to<JsonArray>();
  for (size_t i = offset; i < all.size() && i - offset < limit; i++) {
    JsonObject item = files.add<JsonObject>();
    if (art) item["t"] = deck::artName((int)i);
    item["n"] = !art && deck::wallSource() == 2 ? String(daily ? "d/" : "m/") + all[i].name() : all[i].name();
    item["s"] = all[i].size;
  }
  doc["count"] = all.size();
  doc["offset"] = offset;
  doc["limit"] = limit;
  doc["gallery"] = art ? "b" : daily ? "d" : "m";
  doc["source"] = deck::wallSource();
  doc["current"] = deck::wallCurrent(p);
  doc["pinned"] = deck::wallPinned(p);
  doc["legacy"] = LittleFS.exists(wallFile(p));
  doc["free"] = deck::wallFreeBytes();
  doc["total"] = deck::wallTotalBytes();
  doc["sd"]["enabled"] = dispSettings.sdCard;
  doc["sd"]["mounted"] = deck::wallOnSd();
  doc["sd"]["error"] = deck::wallSdError();
  doc["sd"]["mode"] = deck::wallSdMode();
  doc["sd"]["sdmmcError"] = deck::wallSdmmcError();
  doc["sd"]["log"] = deck::wallSdLog();
  doc["sd"]["format"] = deck::wallSdFormatResult();
  doc["sd"]["indexMs"] = deck::wallIndexMs();
  // Index copies on the card; on LittleFS each would be a directory scan.
  for (int orient = 0; orient < 2 && deck::wallOnSd(); orient++) {
    doc["sd"]["own"][orient] = deck::wallListDir(deck::wallDir(orient, false)).size();
    doc["sd"]["daily"][orient] = deck::wallListDir(deck::wallDir(orient, true)).size();
  }
  server.sendHeader("Cache-Control", "no-store");
  sendJson(doc);
}

// A built-in picture as a small BMP for the portal.
static void sendArtThumb(int index, bool portrait) {
  struct Bmp {
    uint8_t* px;
    int w, h, stride;
  } bmp;
  const int sw = deck::screenW(portrait), sh = deck::screenH(portrait);
  bmp.w = portrait ? 160 * sw / sh : 160;
  bmp.h = portrait ? 160 : 160 * sh / sw;
  bmp.stride = (bmp.w * 3 + 3) & ~3;
  const size_t size = 54 + bmp.stride * bmp.h;
  uint8_t* out = (uint8_t*)heap_caps_calloc(1, size, MALLOC_CAP_SPIRAM);
  if (!out) {
    sendJsonMessage(500, false, "out of memory");
    return;
  }
  bmp.px = out + 54;
  const auto put = [&](int at, uint32_t v) { memcpy(out + at, &v, 4); };
  out[0] = 'B';
  out[1] = 'M';
  put(2, size);
  put(10, 54);
  put(14, 40);
  put(18, bmp.w);
  put(22, bmp.h);
  out[26] = 1;
  out[28] = 24;
  const bool ok = deck::artDraw(index, bmp.w, bmp.h, {}, [](void* ctx, int y, const uint8_t* rgb) {
    const Bmp& b = *(Bmp*)ctx;
    uint8_t* d = b.px + (b.h - 1 - y) * b.stride;
    for (int x = 0; x < b.w; x++, d += 3, rgb += 3) {
      d[0] = rgb[2];
      d[1] = rgb[1];
      d[2] = rgb[0];
    }
  }, &bmp);
  server.sendHeader("Cache-Control", "public, max-age=3600");
  if (ok) server.send_P(200, "image/bmp", (PGM_P)out, size);
  else sendJsonMessage(500, false, "out of memory");
  heap_caps_free(out);
}

static void handleWallsFile() {
  bool p;
  if (!wallOrientation(p)) return;
  const String name = wallApiRef(server.arg("n"));
  if (!deck::wallValidRef(name)) {
    sendJsonMessage(400, false, "invalid file name");
    return;
  }
  if (deck::wallArtIndex(name) >= 0) {
    sendArtThumb(deck::wallArtIndex(name), p);
    return;
  }
  File f = deck::wallFs().open(deck::wallGalleryPath(p, name), "r");
  if (!f) {
    sendJsonMessage(404, false, "picture not found");
    return;
  }
  server.sendHeader("Cache-Control", "public, max-age=3600");
  sendFile(f, "image/jpeg");
}

// Photo effects stored in one picture: GET reads them, POST (cfg = the JSON object) rewrites the file.
static void handleWallsFx() {
  bool p;
  if (!wallOrientation(p)) return;
  const String name = wallApiRef(server.arg("n"));
  if (!deck::wallValidRef(name) || deck::wallArtIndex(name) >= 0) {
    sendJsonMessage(400, false, "not an own or daily picture");
    return;
  }
  if (!deck::wallExists(p, name)) {
    sendJsonMessage(404, false, "picture not found");
    return;
  }
  deck::WallFx fx;
  if (server.method() == HTTP_POST) {
    JsonDocument in;
    if (deserializeJson(in, server.arg("cfg")) || !in.is<JsonObject>()) {
      sendJsonMessage(400, false, "invalid effects");
      return;
    }
    if (strlen(in["glow"] | "") >= sizeof(fx.glow)) {
      sendJsonMessage(400, false, "glow points too long");
      return;
    }
    deck::wallFxFromJson(in.as<JsonVariantConst>(), fx);
    if (!deck::wallFxWrite(p, name, fx)) {
      sendJsonMessage(409, false, "busy loading a wallpaper or the file could not be written, try again");
      return;
    }
  } else {
    deck::wallFxRead(deck::wallGalleryPath(p, name).c_str(), fx);
  }
  JsonDocument doc;
  doc["ok"] = true;
  deck::wallFxToJson(fx, doc.as<JsonObject>());
  sendJson(doc);
}

static void wallUploadCleanup() {
  if (wallUpload) wallUpload.close();
  deck::wallFs().remove(wallUploadPath());
}

// The single picture of old firmware goes with the first own one, unless the wallpaper shows
// another gallery: a slideshow tile's upload must not take the wallpaper away.
static bool wallReplacesLegacy() { return !deck::wallOnSd() && (deck::wallSource() == 0 || deck::wallSource() == 2); }

// Free space plus the legacy picture a stored JPEG replaces. usedBytes() walks
// the whole file system, so uploads measure once, not per chunk.
static uint64_t wallRoom(bool portrait) {
  uint64_t room = deck::wallFreeBytes();
  if (!wallReplacesLegacy()) return room;
  File f = LittleFS.open(wallFile(portrait), "r");
  if (f) room += f.size();
  return room;
}
static uint64_t wallUploadRoom;

static void handleWallUpload() {
  if (!multipartRequest()) return;
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (wallParts++ == 0) {
      wallError = "";
      wallComplete = false;
      wallBytes = 0;
      const bool daily = server.arg("gallery") == "d";
      if (!deck::wallOnSd() && !deck::deckFsReady()) wallError = "file system not available";
      else if (daily && !deck::wallValidName(server.arg("n"))) wallError = "daily uploads need n=<8 hex>.jpg";
      else if (daily && deck::dailyRunning()) wallError = "the deck is downloading daily pictures";
      else {
        wallUploadCleanup();
        wallUploadRoom = wallRoom(server.arg("o") == "p");
      }
    }
    if (wallParts != 1 || up.name != "wall") wallError = "expected one wall file";
    if (!wallError.length()) {
      wallUpload = deck::wallFs().open(wallUploadPath(), "w");
      if (!wallUpload) wallError = "cannot create the file";
    }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    esp_task_wdt_reset();
    if (wallError.length() || !wallUpload) return;
    wallBytes += up.currentSize;
    if (wallBytes > deck::WALL_MAX_JPEG) wallError = "picture too large";
    else if (wallUploadRoom < deck::WALL_RESERVE + wallBytes) wallError = "flash full";
    else if (wallUpload.write(up.buf, up.currentSize) != up.currentSize) wallError = "flash full";
    if (wallError.length()) wallUploadCleanup();
  } else if (up.status == UPLOAD_FILE_END || up.status == UPLOAD_FILE_ABORTED) {
    if (wallUpload) wallUpload.close();
    wallComplete = up.status == UPLOAD_FILE_END && wallParts == 1 && !wallError.length();
    if (up.status == UPLOAD_FILE_ABORTED) {
      wallError = "upload aborted";
      wallUploadCleanup();
      wallParts = 0;
    }
  }
}

static void handleWallFinish() {
  String err = wallError;
  const bool complete = wallComplete && wallParts == 1 && multipartRequest();
  wallError = "";
  wallParts = 0;
  wallComplete = false;
  bool p;
  if (!wallOrientation(p)) { wallUploadCleanup(); return; }
  if (!complete && !err.length()) err = "expected one JPEG file";
  if (!err.length() && !deck::wallValidateJpeg(wallUploadPath(), p))
    err = String("expected a baseline ") + deck::screenW(p) + "x" + deck::screenH(p) + " JPEG";
  if (!err.length() && wallRoom(p) < deck::WALL_RESERVE) err = "flash full";
  // Daily archive upload (PC download): keeps the URL-based name so the deck dedupes it.
  if (server.arg("gallery") == "d") {
    const String name = server.arg("n");
    const String path = String(deck::wallDir(p, true)) + "/" + name;
    const bool dup = deck::wallFs().exists(path);
    if (!err.length() && !dup) {
      deck::wallFs().mkdir(deck::wallRoot());
      deck::wallFs().mkdir(deck::wallDir(p, true));
      if (!deck::wallFs().rename(wallUploadPath(), path)) err = "could not store the picture";
      else {
        deck::wallIndexChanged(p, true, name);
        deck::dailyTrim(p);
        if (deck::wallDaily()) deck::wallGalleryChanged(p);
      }
    }
    wallUploadCleanup();
    if (err.length()) sendJsonMessage(400, false, err.c_str());
    else sendJsonMessage(200, true, dup ? "already there" : "stored");
    return;
  }
  auto files = deck::wallListDir(deck::wallDir(p, false));
  const uint32_t last = files.empty() ? 0 : strtoul(files.back().name().c_str(), nullptr, 16);
  if (!err.length() && last == UINT32_MAX) err = "file counter exhausted";
  char name[13];
  snprintf(name, sizeof(name), "%08lx.jpg", (unsigned long)(last + 1));
  if (!err.length()) {
    deck::wallCurrent(p);  // Capture the empty gallery before adding its first file.
    deck::wallFs().mkdir(deck::wallRoot());
    deck::wallFs().mkdir(deck::wallDir(p, false));
    const String path = String(deck::wallDir(p, false)) + "/" + name;
    if (!deck::wallFs().rename(wallUploadPath(), path)) err = "could not store the picture";
    else if (wallRoom(p) < deck::WALL_RESERVE) {
      deck::wallFs().remove(path);
      err = "flash full";
    } else if (wallReplacesLegacy()) {
      LittleFS.remove(wallFile(p));
      if (deck::wallFreeBytes() < deck::WALL_RESERVE) {  // it did not go
        deck::wallFs().remove(path);
        err = "flash full";
      }
    }
  }
  if (err.length()) {
    wallUploadCleanup();
    sendJsonMessage(400, false, err.c_str());
    return;
  }
  deck::wallIndexChanged(p, false, name);
  deck::wallGalleryChanged(p);
  // The first own picture goes up at once, unless the wallpaper shows another gallery.
  if (files.empty() && (deck::wallSource() == 0 || deck::wallSource() == 2))
    deck::wallRequest(p, deck::wallSource() == 2 ? "m/" + String(name) : String(name));
  const int index = server.arg("i").toInt(), count = server.arg("c").toInt();
  if (index > 0 && count >= index) {
    char toast[48];
    snprintf(toast, sizeof(toast), "Wallpaper %d/%d", index, count);
    deckToast(toast);
  }
  handleWallsStatus();
}

// Pictures of photo tiles: GET lists them, ?n= sends one. The upload's answer carries the new name.
static File photoUpload;
static String photoError;
static size_t photoBytes;
static int photoParts;
static bool photoComplete;

static void handlePhotos() {
  const String name = server.arg("n");
  if (name.length()) {
    File f;
    if (deck::wallValidName(name)) f = deck::wallFs().open(String(deck::photoDir()) + "/" + name, "r");
    if (!f) {
      sendJsonMessage(404, false, "picture not found");
      return;
    }
    server.sendHeader("Cache-Control", "public, max-age=3600");
    sendFile(f, "image/jpeg");
    return;
  }
  JsonDocument doc;
  doc["ok"] = true;
  doc["max"] = deck::photoMax();
  doc["maxJpeg"] = (uint32_t)deck::photoMaxBytes();
  doc["sd"] = deck::wallOnSd();
  JsonArray files = doc["files"].to<JsonArray>();
  for (const auto& f : deck::photoFiles()) files.add(f.name());
  sendJson(doc);
}

static void photoUploadCleanup() {
  if (photoUpload) photoUpload.close();
  deck::wallFs().remove(deck::photoTemp());
  photoParts = 0;
  photoBytes = 0;
  photoComplete = false;
  photoError = "";
}

static void handlePhotoUpload() {
  if (!multipartRequest()) return;
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    if (photoParts == 0) {
      photoUploadCleanup();
      if (!deck::wallOnSd() && !deck::deckFsReady()) photoError = "file system not available";
      else if ((int)deck::photoFiles().size() >= deck::photoMax())
        photoError = "the deck holds " + String(deck::photoMax()) + " tile pictures, delete one first";
      else if (deck::wallFreeBytes() < deck::WALL_RESERVE + deck::photoMaxBytes()) photoError = "storage full";
      else {
        deck::wallFs().mkdir(deck::photoDir());
        photoUpload = deck::wallFs().open(deck::photoTemp(), "w");
        if (!photoUpload) photoError = "cannot create the file";
      }
    } else {
      photoError = "expected one picture";
    }
    photoParts++;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    esp_task_wdt_reset();
    if (photoError.length() || !photoUpload) return;
    photoBytes += up.currentSize;
    if (photoBytes > deck::photoMaxBytes()) photoError = "picture too large";
    else if (photoUpload.write(up.buf, up.currentSize) != up.currentSize) photoError = "storage full";
  } else {
    if (photoUpload) photoUpload.close();
    photoComplete = up.status == UPLOAD_FILE_END && photoBytes && photoBytes == up.totalSize;
    if (up.status == UPLOAD_FILE_ABORTED) photoUploadCleanup();
  }
}

static void handlePhotoFinish() {
  String err = photoError;
  if (!err.length() && (photoParts != 1 || !photoComplete || !multipartRequest())) err = "expected one JPEG file";
  if (!err.length() && !deck::photoValidate(deck::photoTemp())) err = "expected a baseline JPEG";
  String name;
  if (!err.length()) {
    const auto files = deck::photoFiles();
    char next[13];
    // By time, so a deleted picture's name does not come back while browsers still cache it.
    const uint32_t last = files.empty() ? 0 : (uint32_t)files.back().id;
    const uint32_t now = (uint32_t)time(nullptr);
    snprintf(next, sizeof(next), "%08lx.jpg", (unsigned long)(now > 1700000000 ? std::max(last + 1, now) : esp_random() >> 2));
    name = next;
    const String path = String(deck::photoDir()) + "/" + name;
    if (deck::wallFs().exists(path) || !deck::wallFs().rename(deck::photoTemp(), path)) err = "could not store the picture";
  }
  photoUploadCleanup();
  if (err.length()) {
    sendJsonMessage(400, false, err.c_str());
    return;
  }
  JsonDocument doc;
  doc["ok"] = true;
  doc["name"] = name;
  sendJson(doc);
}

static void handlePhotoDelete() {
  const String name = server.arg("n");
  if (!deck::wallValidName(name) || !deck::wallFs().remove(String(deck::photoDir()) + "/" + name)) {
    sendJsonMessage(404, false, "picture not found");
    return;
  }
  deckPhotoDeleted(String(deck::photoDir()) + "/" + name);
  sendJsonMessage(200, true, "deleted");
}

// Keep this separate from the multipart route so POST query arguments survive.
static void handleWallRemove() {
  bool p;
  if (!wallOrientation(p)) return;
  if (deck::deckFsReady()) LittleFS.remove(wallFile(p));
  deck::wallGalleryChanged(p);
  handleWallStatus();
}

static void handleWallsDelete() {
  bool p;
  if (!wallOrientation(p)) return;
  const String names = server.arg("n");
  deck::WallVector<uint64_t> selected;
  if (names == "*") {
    for (const auto& f : deck::wallListDir(deck::wallDir(p, wallApiDaily())))
      selected.push_back((uint64_t)(uint32_t)f.id | (uint64_t)wallApiDaily() << 32);
  } else {
    int start = 0;
    do {
      const int comma = names.indexOf(',', start);
      const String name = wallApiRef(comma < 0 ? names.substring(start) : names.substring(start, comma));
      if (!deck::wallValidRef(name) || deck::wallArtIndex(name) >= 0) {
        sendJsonMessage(400, false, "invalid file name");
        return;
      }
      selected.push_back(deck::wallId(name));
      if (comma < 0) break;
      start = comma + 1;
    } while (true);
  }
  deck::wallCurrent(p);
  bool ok = true;
  const deck::WallFiles have[2] = {deck::wallListDir(deck::wallDir(p, false)),
                                   deck::wallListDir(deck::wallDir(p, true))};
  for (uint64_t id : selected) {
    const deck::WallFile file = {id, 0, 0};
    const String name = file.name();
    const bool daily = id >> 32;
    const auto& list = have[daily];
    const bool listed = std::any_of(list.begin(), list.end(), [id](const deck::WallFile& f) {
      return (uint32_t)f.id == (uint32_t)id;
    });
    if (listed) {
      ok &= deck::wallRemoveFile(p, daily, name);
      deckPhotoDeleted(String(deck::wallDir(p, daily)) + "/" + name);
    }
    esp_task_wdt_reset();
  }
  deck::wallGalleryChanged(p);
  if (!ok) { sendJsonMessage(500, false, "could not delete a picture"); return; }
  handleWallsStatus();
}

static void handleWallsShow() {
  bool p;
  if (!wallOrientation(p)) return;
  String name = wallApiRef(server.arg("n"));
  if (!deck::wallValidRef(name)) { sendJsonMessage(400, false, "invalid file name"); return; }
  if (deck::wallArtIndex(name) >= 0) {
    const auto files = deck::wallFiles(p);
    if (files.empty() || files.front().name() != deck::wallArtFiles().front().name()) {
      sendJsonMessage(400, false, "picture is outside the selected source");
      return;
    }
  } else if (deck::wallSource() != 2) {
    if ((name[0] == 'd') != (deck::wallSource() == 1)) {
      sendJsonMessage(400, false, "picture is outside the selected source");
      return;
    }
    name = name.substring(2);
  }
  if (!deck::wallExists(p, name)) {
    sendJsonMessage(404, false, "picture not found");
    return;
  }
  if (deck::wallArtIndex(name) < 0 && !deck::wallValidateJpeg(deck::wallGalleryPath(p, name).c_str(), p)) {
    sendJsonMessage(400, false, "picture does not have this screen's size");
    return;
  }
  if (!deck::wallPin(p, name)) { sendJsonMessage(500, false, "could not save pin"); return; }
  deck::wallNightSkip(p);
  deck::wallRequest(p, name);
  sendJsonMessage(200, true, "Wallpaper queued.");
}

static void handleDailyRun() {
  if (!deck::dailyStart()) sendJsonMessage(409, false, "already fetching, offline, a printer has a job, or waiting for clock sync");
  else sendJsonMessage(200, true, "Fetching daily pictures.");
}

static void handleDailyStatus() {
  JsonDocument doc(psramJson());
  deck::dailyStatus(doc.to<JsonObject>());
  server.sendHeader("Cache-Control", "no-store");
  sendJson(doc);
}

static void handleWallsNext() {
  deck::wallNightSkip((dispSettings.rotation & 1) == 0);
  if (!deck::wallNext((dispSettings.rotation & 1) == 0)) {
    sendJsonMessage(404, false, "gallery is empty");
    return;
  }
  sendJsonMessage(200, true, "Wallpaper queued.");
}

// GET /api/deck/perf[?min=ms] - bench hook: counters since the last read, then
// a new window that keeps the loop passes slower than min (default 25 ms).
void cpuBusy(float out[2]);
// GET /api/deck/cpu - bench hook: busy % of each core since the last read.
static void handleCpu() {
  float b[2];
  cpuBusy(b);
  char t[64];
  snprintf(t, sizeof(t), "{\"core0\":%.1f,\"core1\":%.1f}", b[0], b[1]);
  server.send(200, "application/json", t);
}

static void handlePerf() {
  String out;
  deckPerfJson(out, (uint32_t)constrain(server.hasArg("min") ? server.arg("min").toInt() : 25, 1, 1000) * 1000);
  server.send(200, "application/json", out);
}

// POST /api/deck/weather-preview?code=95[&night=1] - bench hook: weather tiles
// show this WMO code and every icon kind in the forecast until the next fetch.
// GET /api/debug/anim - bench hook: the animation timing events since the last
// read (debug_anim.h). POST ?on=1|0 starts or stops the log; off by default.
static void handleDebugAnimGet() {
  String out;
  danimDrain(out);
  server.send(200, "text/plain", out);
}

static void handleDebugAnimPost() {
  const bool on = danimEnable(server.arg("on") == "1");
  server.send(200, "application/json", on ? "{\"on\":true}" : "{\"on\":false}");
}

static void handleWeatherPreview() {
  const bool ok = deck::weatherPreview(constrain((int)server.arg("code").toInt(), 0, 99), server.arg("night") != "1");
  sendJsonMessage(ok ? 200 : 409, ok, ok ? "Preview shown until the next fetch" : "No weather data yet");
}

static void handleFrameGet() {
  JsonDocument doc;
  deckFrameJson(doc.to<JsonObject>());
  sendJson(doc);
}

static void handleFramePost() {
  const String op = server.arg("op");
  if (op != "enter" && op != "exit" && op != "next") {
    sendJsonMessage(400, false, "Expected enter, exit or next.");
    return;
  }
  if (!deckFrameCommand(op)) {
    sendJsonMessage(409, false, "Photo frame not available now.");
    return;
  }
  handleFrameGet();
}

// POST /api/deck/bench?n=5 - bench hook, time a render of the shown page.
static void handleDeckBench() {
  uint32_t avg = 0, mx = 0;
  if (!deckBenchRender(server.hasArg("n") ? server.arg("n").toInt() : 5, avg, mx)) {
    sendJsonMessage(409, false, "Not possible now");
    return;
  }
  server.send(200, "application/json", String("{\"avg_us\":") + avg + ",\"max_us\":" + mx + "}");
}

// POST /api/deck/prefs?header=0|1 - deck display preferences.
static void handleDeckPrefs() {
  if (server.hasArg("header")) deckSetHeader(server.arg("header") != "0");
  sendJsonMessage(200, true, "Saved");
}

// POST /api/deck/notify - a notification, JSON body (GUIDE.md): queued, shown in turn.
static void handleDeckNotify() {
  if (!server.hasArg("plain")) {
    sendJsonMessage(400, false, "Empty body");
    return;
  }
  JsonDocument doc(psramJson());
  if (deserializeJson(doc, server.arg("plain"))) {
    sendJsonMessage(400, false, "The body is not valid JSON");
    return;
  }
  String err;
  if (!deckNotify(doc.as<JsonVariantConst>(), err)) {
    sendJsonMessage(400, false, err.c_str());
    return;
  }
  sendJsonMessage(200, true, (doc["dismiss"] | false) ? "Dismissed" : "Queued");
}

// POST /api/deck/card?tile=<id>[&player=1] - bench hook, open a tile's detail card
// (player=1: the player card an HA media tile's cover opens).
static void handleDeckCard() {
  const bool ok = deckTestCard(server.arg("tile"), server.arg("player") == "1");
  sendJsonMessage(ok ? 200 : 404, ok, ok ? "Card open" : "No such tile");
}

// POST /api/deck/timer?op=start|add|pause|resume|cancel|act&v= - bench hook for
// the clock card; GET = the timer's state.
static void handleTimerGet() {
  JsonDocument doc;
  deckTimerJson(doc.to<JsonObject>());
  sendJson(doc);
}

// GET /api/deck/live - bench hook: the moving wallpaper details and their cost.
// POST ?fx=0..7&every=ms&min=s&max=s sets them (RAM only).
static void handleLiveGet() {
  JsonDocument doc;
  deckLiveJson(doc.to<JsonObject>());
  sendJson(doc);
}

static void handleLivePost() {
  const auto num = [](const char* k) { return server.hasArg(k) ? server.arg(k).toInt() : -1; };
  deckLiveSet(num("fx"), num("every"), num("min"), num("max"));
  handleLiveGet();
}

static void handleTimerPost() {
  if (!deckTimerCommand(server.arg("op"), server.arg("v").toInt())) {
    sendJsonMessage(409, false, "Not possible now");
    return;
  }
  handleTimerGet();
}

// POST /api/deck/http-test, body = an "http" action object: queue it, answer
// {ticket}. GET ?ticket=N: {done, code, err, body}. POST ?sensor=1 tests a sensor GET.
static void handleHttpTestPost() {
  String err;
  deck::TileAction a;
  const String& body = server.arg("plain");
  if (!deck::deckActionParse(body.c_str(), body.length(), a, &err) || a.kind != deck::ACT_HTTP) {
    sendJsonMessage(400, false, err.length() ? err.c_str() : "Not an http action");
    return;
  }
  const bool sensor = server.arg("sensor") == "1";
  if (sensor && (a.method != "GET" || a.body.length())) {
    sendJsonMessage(400, false, "HTTP sensors use GET without a body");
    return;
  }
  const uint32_t t = deck::httpTestStart(a, sensor);
  if (!t) {
    sendJsonMessage(503, false, "Busy, try again");
    return;
  }
  server.send(200, "application/json", String("{\"ticket\":") + t + "}");
}

static void handleHttpTestGet() {
  int code = 0;
  String err;
  std::shared_ptr<char> body;
  JsonDocument doc(psramJson());
  doc["done"] = deck::httpTestResult((uint32_t)server.arg("ticket").toInt(), code, err, body);
  if (doc["done"]) {
    doc["code"] = code;
    doc["err"] = err;
    doc["body"] = body ? body.get() : "";
  }
  const size_t len = measureJson(doc);
  char* out = (char*)heap_caps_malloc(len + 1, MALLOC_CAP_SPIRAM);
  if (!out || doc.overflowed()) {
    heap_caps_free(out);
    sendJsonMessage(503, false, "No PSRAM for HTTP test result");
    return;
  }
  serializeJson(doc, out, len + 1);
  streamAsset(out, len, "application/json", "no-store");
  heap_caps_free(out);
}

// Pairing, called by the companion: POST /api/pc/pair?id=<pc_id> shows a code
// on the device; POST /api/pc/pair/confirm?id=&code= answers {"key"} once.
// POST /api/pc/pair?id=<pc_id>[&mode=tap]. Tap mode answers a token for
// /api/pc/pair/confirm; without it the device shows a code (older companions).
static void handlePcPair() {
  String token, err;
  const bool tap = server.arg("mode") == "tap";
  if (!pcPairStart(server.arg("id"), tap, token, err)) {
    sendJsonMessage(409, false, err.c_str());
    return;
  }
  if (!tap) {
    sendJsonMessage(200, true, "Enter the code shown on the device");
    return;
  }
  JsonDocument doc;
  doc["success"] = true;
  doc["message"] = "Tap Allow on the device";
  doc["token"] = token;
  sendJson(doc);
}

// 202 while a tap pairing waits for Allow; the companion polls.
static void handlePcPairConfirm() {
  String key, err;
  bool waiting;
  if (!pcPairConfirm(server.arg("id"), server.arg("code"), server.arg("token"), key, waiting, err)) {
    sendJsonMessage(waiting ? 202 : 403, false, err.c_str());
    return;
  }
  JsonDocument doc;
  doc["success"] = true;
  doc["key"] = key;
  sendJson(doc);
  deckToast(tx(L_T_PC_PAIRED));
}

static void handlePcPairCancel() {
  pcPairCancel();
  sendJsonMessage(200, true, "Pairing cancelled");
}

// GET /api/deck/values - what the portal's editor shows on the tiles: "link", "ha"
// (haValuesJson), "clock" and "pc": {"<id>" or "@deck": [[metric id, text], ...]}.
static void handleDeckValues() {
  JsonDocument doc(psramJson());
  doc["link"] = deck::haLinkName(deck::haLink());
  deck::haValuesJson(doc["ha"].to<JsonObject>());
  if (backlightTimeValid()) {
    const time_t now = time(nullptr);
    struct tm lt;
    localtime_r(&now, &lt);
    char text[8];
    snprintf(text, sizeof(text), netSettings.use24h ? "%02d:%02d" : "%d:%02d",
             netSettings.use24h ? lt.tm_hour : (lt.tm_hour + 11) % 12 + 1, lt.tm_min);
    doc["clock"] = text;
  }
  JsonObject pcs = doc["pc"].to<JsonObject>();
  const auto add = [&pcs](const char* id, const PcSource& src) {
    JsonArray list = pcs[id].to<JsonArray>();
    for (uint8_t i = 0; i < src.data.count; i++) {
      const PcMetric& m = src.data.metrics[i];
      if (!isfinite(m.value)) continue;
      JsonArray v = list.add<JsonArray>();
      v.add(m.id);
      v.add(deckMetricText(&src, m));
    }
  };
  for (int p = 0; p < MAX_PCS; p++)
    if (pcSources[p].used && pcSources[p].data.online) add(pcSources[p].id, pcSources[p]);
  if (const PcSource* dev = deviceSource()) add("@deck", *dev);
  if (doc.overflowed()) return sendJsonMessage(500, false, "Out of memory");
  sendJson(doc);
}

// GET /api/pc/status?id=<pc_id> -> {"known", "paired"}: the companion checks the
// device still holds its key (it is gone after a flash erase).
static void handlePcStatus() {
  bool paired = false;
  const bool known = pcPairedState(server.arg("id"), paired);
  JsonDocument doc;
  doc["known"] = known;
  doc["paired"] = known && paired;
  sendJson(doc);
}

// POST /api/pc/forget?id=<pc_id> - drop a PC from the known list.
static void handlePcForget() {
  const bool ok = pcForget(server.arg("id"));
  sendJsonMessage(ok ? 200 : 404, ok, ok ? "PC removed" : "No such PC");
}

// POST /api/deck/tap?tile=<id>[&hold=1 | &preset=<n>] - bench hook, a tap or hold
// on a tile (runs its action, or opens the confirm card), or on a light preset key.
static void handleDeckTap() {
  const bool ok = server.hasArg("preset") ? deckTestPreset(server.arg("tile"), server.arg("preset").toInt())
                                          : deckTestTap(server.arg("tile"), server.arg("hold") == "1");
  sendJsonMessage(ok ? 200 : 404, ok, ok ? "Tapped" : "No such tile");
}

// POST /api/deck/slide?tile=<id>&pct=0..100 - bench hook, a slider tile drag
// ending at pct (sends it to HA like a real one).
static void handleDeckSlide() {
  const bool ok = deckTestSlide(server.arg("tile"), server.arg("pct").toInt());
  sendJsonMessage(ok ? 200 : 409, ok, ok ? "Sent" : "No such slider, or HA not connected");
}

// POST /api/deck/confirm?ok=1|0 - bench hook, answer the open confirm card.
static void handleDeckConfirm() {
  const bool ok = deckTestConfirm(server.arg("ok") == "1");
  sendJsonMessage(ok ? 200 : 409, ok, ok ? "OK" : "No confirm card open");
}

// POST /api/deck/pin?keys=<0-9, < back, k OK> - bench hook, types on the open PIN pad.
static void handleDeckPin() {
  const bool ok = deckTestPin(server.arg("keys"));
  sendJsonMessage(ok ? 200 : 409, ok, ok ? "OK" : "No PIN pad open");
}

// POST /api/deck/edit?op=open|touch|move|remove|done|cancel[&tile=<index>&x=&y=&w=&h=]
// - bench hook, drives the on-device edit mode. x, y, w, h in half cells.
static void handleDeckEdit() {
  const bool ok = deckTestEdit(server.arg("op"), server.arg("tile").toInt(), server.arg("x").toInt(),
                               server.arg("y").toInt(), server.arg("w").toInt(), server.arg("h").toInt());
  sendJsonMessage(ok ? 200 : 409, ok, ok ? "OK" : "Not possible now");
}

// POST /api/deck/panel?open=1|0 - bench hook, quick panel slide.
static void handleDeckPanel() {
  const bool open = !server.hasArg("open") || server.arg("open") != "0";
  const bool ok = deckTestPanel(open);
  sendJsonMessage(ok ? 200 : 409, ok, ok ? "Panel slide started" : "Panel slide not possible now");
}

// POST /api/deck/screen?state=splash|setup|connecting|connected|ota|deck
// [&done=&total=|&ok=1|&fail=msg][&shot=1] - bench hook for system screens.
static void handleDeckScreen() {
  const String st = server.arg("state");
  ScreenState s = SCREEN_DECK;
  if (st == "splash") s = SCREEN_SPLASH;
  else if (st == "setup") s = SCREEN_AP_MODE;
  else if (st == "connecting") s = SCREEN_CONNECTING_WIFI;
  else if (st == "connected") s = SCREEN_WIFI_CONNECTED;
  else if (st == "ota") s = SCREEN_OTA_UPDATE;
  setScreenState(s);
  displayTick();
  if (s == SCREEN_OTA_UPDATE) {
    if (server.hasArg("fail")) deck::sysOtaResult(false, server.arg("fail").c_str());
    else if (server.hasArg("ok")) deck::sysOtaResult(true, "");
    else deck::sysOtaProgress(server.arg("done").toInt(), server.arg("total").toInt());
  }
  // shot=1: answer with the frame at once, before loop() moves on from a boot screen.
  if (server.hasArg("shot")) {
    deckRefreshNow();
    delay(60);  // the flush task picks the frame up asynchronously
    handleLiveScreenshot();
    return;
  }
  sendJsonMessage(200, true, "Screen set");
}

// ---------------------------------------------------------------------------
//  OTA (multipart upload to /ota/upload)
// ---------------------------------------------------------------------------
// The whole upload runs inside one handleClient() pass, so the update screen
// is redrawn from here, a few times a second.
static ScreenState otaPrevScreen = SCREEN_DECK;
static uint32_t otaLastDrawMs = 0;
static uint32_t otaFailedAt = 0;

static void otaDraw(uint32_t done, uint32_t total) {
  otaLastDrawMs = millis();
  deck::sysOtaProgress(done, total);
  deckRefreshNow();
}

static void otaShowProgress(uint32_t done, bool force) {
  if (!force && millis() - otaLastDrawMs < 150) return;
  // The request body is the firmware plus a few hundred bytes of multipart.
  const size_t total = server.clientContentLength();
  otaDraw(done, total > done ? (uint32_t)total : 0);
}

static void otaFail(const String& message) {
  otaError = message;
  otaInProgress = false;
  Serial.printf("OTA: failed: %s\n", message.c_str());
  deck::sysOtaResult(false, message.c_str());
  deckRefreshNow();
  otaFailedAt = millis();
}

static bool otaSucceeded = false;  // this request carried a complete image

static bool otaActivated = false;  // the next start is another firmware: no more requests

static void otaStart() {
  otaError = "";
  otaInProgress = true;
  otaFailedAt = 0;
  fwKeepLayout();
  if (getScreenState() != SCREEN_OTA_UPDATE) otaPrevScreen = getScreenState();
  setScreenState(SCREEN_OTA_UPDATE);
  deck::sysScreenRelayout();  // a retry right after a failure starts clean
  displayTick();
  otaShowProgress(0, true);
}

static void handleOtaUpload() {
  if (!multipartRequest()) return;
  HTTPUpload& upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    if (otaActivated) return;  // a second file in the same form
    otaFirstChunk = true;
    if (fwPending()) {
      otaError = FW_PENDING;
      return;
    }
    otaStart();
    Serial.printf("OTA: start, file=%s\n", upload.filename.c_str());

    const esp_partition_t* partition = esp_ota_get_next_update_partition(NULL);
    if (!partition) {
      otaFail("No OTA partition found");
      return;
    }
    if (!Update.begin(partition->size)) {
      otaFail("OTA begin failed: " + String(Update.errorString()));
      return;
    }
    if (server.hasHeader("X-MD5")) {
      String md5 = server.header("X-MD5");
      if (md5.length() == 32) Update.setMD5(md5.c_str());
    }

  } else if (upload.status == UPLOAD_FILE_WRITE) {
    // loop() cannot feed the task watchdog during the upload, a refused one included.
    esp_task_wdt_reset();
    if (!otaInProgress) return;
    if (otaFirstChunk && upload.currentSize > 0) {
      otaFirstChunk = false;
      if (upload.buf[0] != 0xE9) {
        Update.abort();
        otaFail("Not a firmware file");
        return;
      }
    }
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      const String err = Update.errorString();
      Update.abort();
      otaFail(err);
      return;
    }
    otaShowProgress(upload.totalSize, false);

  } else if (upload.status == UPLOAD_FILE_END) {
    if (!otaInProgress) return;
    if (Update.end(true)) {
      Serial.printf("OTA: success, %u bytes\n", upload.totalSize);
      otaInProgress = false;
      otaSucceeded = true;
      // Here, not in handleOtaFinish(): that one is skipped when the client drops now.
      otaActivated = true;
      scheduleRestart(1500);
      deck::sysOtaResult(true, "");
      deckRefreshNow();
    } else {
      otaFail(Update.errorString());
    }

  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    if (!otaInProgress) return;
    Update.abort();
    otaFail("Upload aborted");
  }
}

static void handleOtaFinish() {
  if (!otaError.length() && !otaSucceeded) otaError = "No firmware file in the request";
  otaSucceeded = false;
  if (otaError.length() > 0) {
    JsonDocument doc;
    doc["status"] = "error";
    doc["message"] = otaError;
    sendJson(doc, 400);
    otaError = "";
    return;
  }
  server.send(200, "application/json",
    "{\"status\":\"ok\",\"message\":\"Update successful. Restarting...\"}");
}

// ---------------------------------------------------------------------------
//  Firmware versions (fw_update.h)
// ---------------------------------------------------------------------------
static String installVersion, installSha;  // set: install at the next loop pass

// GET /api/update - what the portal's Firmware update card needs.
static void handleUpdateGet() {
  JsonDocument doc;
  if (fwReleaseSuffix()) doc["suffix"] = fwReleaseSuffix();
  doc["error"] = otaError;
  fwStatusJson(doc.as<JsonObject>());
  sendJson(doc);
}

// POST /api/update/install (version, sha256) - the page looked both up on GitHub.
static void handleUpdateInstall() {
  const String version = server.arg("version"), sha = server.arg("sha256");
  bool ok = fwReleaseSuffix() && version.length() && version.length() <= 24 && sha.length() == 64;
  for (char c : version) ok = ok && (isalnum((unsigned char)c) || c == '.' || c == '-');
  if (!ok) {
    sendJsonMessage(400, false, "Unknown version");
    return;
  }
  if (fwPending()) {
    sendJsonMessage(409, false, FW_PENDING);
    return;
  }
  if (deck::dailyRunning()) {
    sendJsonMessage(409, false, "Pictures are being downloaded, try again in a minute");
    return;
  }
  installVersion = version;
  installSha = sha;
  sendJsonMessage(200, true, "Downloading. The deck shows the progress and restarts when it is done.");
}

// Blocks the loop like an upload does. Other connections free their RAM for
// TLS and stay off the link to the WiFi chip.
template <typename Install>
static bool runInstall(String& err, Install install) {
  otaStart();
  auto pause = [](bool on) {
    deck::printersHold(on);
    deck::haPause(on);
    mqttPause(on);
    pcMetricsPause(on);
  };
  pause(true);
  esp_task_wdt_delete(NULL);  // connecting can take longer than its timeout
  for (int i = 0; i < 100 && deck::printersBusy(); i++) delay(100);
  const bool ok = install([](uint32_t done, uint32_t total) {
    if (done == total || millis() - otaLastDrawMs >= 150) otaDraw(done, total);
  });
  esp_task_wdt_add(NULL);
  if (!ok) {
    pause(false);
    otaFail(err);
    return false;
  }
  otaInProgress = false;
  otaActivated = true;
  deck::sysOtaResult(true, "");
  deckRefreshNow();
  scheduleRestart(1500);
  return true;
}

static void installRelease() {
  const String version = installVersion;
  installVersion = "";
  String err;
  runInstall(err, [&](void (*progress)(uint32_t, uint32_t)) {
    return fwInstallRelease(version, installSha, progress, err);
  });
}

static void installCoproc() {
  coprocError = "";
  String err;
  if (!runInstall(err, [&](void (*progress)(uint32_t, uint32_t)) { return coprocInstall(progress, err); }))
    coprocError = err;
}

// POST /api/update/previous - restart into the firmware in the other app slot.
static void handleUpdatePrevious() {
  String err = FW_PENDING;
  if (fwPending() || !fwBootPrevious(err)) {
    sendJsonMessage(409, false, err.c_str());
    return;
  }
  sendJsonMessage(200, true, "Restarting into the previous version");
  otaActivated = true;
  scheduleRestart(1000);
}

// GET /api/update/layout?slot=app0 - a stored layout copy; the page posts it to /api/deck.
static void handleUpdateLayout() {
  const String text = fwLayoutCopy(server.arg("slot"));
  if (text.length()) server.send(200, "application/json", text);
  else sendJsonMessage(404, false, "No layout copy");
}

// ---------------------------------------------------------------------------
//  Captive portal
// ---------------------------------------------------------------------------
static void handleCaptiveDetect() {
  server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
  server.sendHeader("Location", "http://192.168.4.1/");
  server.send(302, "text/plain", "");
}

static void handleNotFound() {
  if (isAPMode()) {
    handleCaptiveDetect();
  } else {
    server.send(404, "text/plain", "Not Found");
  }
}

// ---------------------------------------------------------------------------
//  Init & handle
// ---------------------------------------------------------------------------
void initWebServer() {
  server.on("/generate_204", HTTP_GET, handleCaptiveDetect);
  server.on("/gen_204", HTTP_GET, handleCaptiveDetect);
  server.on("/connecttest.txt", HTTP_GET, handleCaptiveDetect);
  server.on("/hotspot-detect.html", HTTP_GET, handleCaptiveDetect);
  server.on("/canonical.html", HTTP_GET, handleCaptiveDetect);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/portal.css", HTTP_GET, handlePortalCss);
  server.on("/portal.js", HTTP_GET, handlePortalJs);
  server.on("/save/wifi", HTTP_POST, handleSaveWifiLegacy);
  server.on("/save/display", HTTP_POST, handleSaveDisplay);
  server.on("/save/pc", HTTP_POST, handleSavePc);
  server.on("/save/sd", HTTP_POST, handleSaveSd);
  server.on("/api/sd/format", HTTP_POST, handleSdFormat);
  server.on("/save/wallpapers", HTTP_POST, handleSaveWallpapers);
  server.on("/save/light", HTTP_POST, handleSaveLight);
  server.on("/save/hardware", HTTP_POST, handleSaveHardware);
#if BOARD_HAS_ENCODER
  server.on("/encoder/preview", HTTP_POST, handleEncoderPreview);
#endif
  server.on("/save/mqtt", HTTP_POST, handleSaveMqtt);
  server.on("/save/advanced", HTTP_POST, handleSaveAdvanced);
  server.on("/save/printers", HTTP_POST, handleSavePrinters);
  server.on("/led/preview", HTTP_POST, handleLedPreview);
  server.on("/haptic/test", HTTP_POST, handleHapticTest);
  server.on("/api/audio", HTTP_GET, handleAudioGet);
  server.on("/api/audio/test", HTTP_POST, handleAudioTest);
  server.on("/api/audio/stop", HTTP_POST, handleAudioStop);
  server.on("/api/agent", HTTP_GET, handleAgentGet);
  server.on("/save/agent", HTTP_POST, handleSaveAgent);
  server.on("/api/agent/start", HTTP_POST, handleAgentStart);
  server.on("/api/agent/stop", HTTP_POST, handleAgentStop);
  server.on("/api/agent/mictest", HTTP_POST, handleAgentMicTest);
  server.on("/api/agent/gain", HTTP_POST, handleAgentGain);
  server.on("/api/agent/record.wav", HTTP_GET, handleAgentRecord);
  server.on("/api/audio/upload", HTTP_POST, handleAudioUploadFinish, portalAuthUpload(handleAudioUpload));
  server.on("/api/audio/delete", HTTP_POST, handleAudioDelete);
  server.on("/save/clock", HTTP_POST, handleSaveClock);
  server.on("/save/network", HTTP_POST, handleSaveNetwork);
  server.on("/save/setup", HTTP_POST, handleSaveSetup);
  server.on("/api/config", HTTP_GET, handleApiConfig);
  server.on("/api/config/export", HTTP_GET, handleConfigExport);
  server.on("/api/config/import", HTTP_POST, handleConfigImport);
  server.on("/api/factory-reset", HTTP_POST, handleFactoryReset);  server.on("/api/status", HTTP_GET, handleApiStatus);
  server.on("/api/coprocessor/update", HTTP_POST, handleCoprocUpdate);
  // /screen.bmp is what the StatNode Companion's preview fetches.
  server.on("/screen.bmp", HTTP_GET, handleLiveScreenshot);
  server.on("/screen_live.bmp", HTTP_GET, handleLiveScreenshot);
  server.on("/api/deck/swipe", HTTP_POST, handleDeckSwipe);
  server.on("/api/deck/demo", HTTP_POST, handleDeckDemo);
  server.on("/api/deck/panel", HTTP_POST, handleDeckPanel);
  server.on("/api/deck/card", HTTP_POST, handleDeckCard);
  server.on("/api/deck/notify", HTTP_POST, handleDeckNotify);
  server.on("/api/deck/live", HTTP_GET, handleLiveGet);
  server.on("/api/deck/live", HTTP_POST, handleLivePost);
  server.on("/api/deck/tap", HTTP_POST, handleDeckTap);
  server.on("/api/deck/timer", HTTP_GET, handleTimerGet);
  server.on("/api/deck/timer", HTTP_POST, handleTimerPost);
  server.on("/api/deck/values", HTTP_GET, handleDeckValues);
  server.on("/api/pc/forget", HTTP_POST, handlePcForget);
  server.on("/api/pc/status", HTTP_GET, handlePcStatus);
  server.on("/api/pc/pair", HTTP_POST, handlePcPair);
  server.on("/api/pc/pair/confirm", HTTP_POST, handlePcPairConfirm);
  server.on("/api/pc/pair/cancel", HTTP_POST, handlePcPairCancel);
  server.on("/api/deck/http-test", HTTP_POST, handleHttpTestPost);
  server.on("/api/deck/http-test", HTTP_GET, handleHttpTestGet);
  server.on("/api/deck/confirm", HTTP_POST, handleDeckConfirm);
  server.on("/api/deck/slide", HTTP_POST, handleDeckSlide);
  server.on("/api/deck/edit", HTTP_POST, handleDeckEdit);
  server.on("/api/deck/pin", HTTP_POST, handleDeckPin);
  server.on("/api/deck/screen", HTTP_POST, handleDeckScreen);
  server.on("/deck", HTTP_GET, handleDeckPage);
  server.on("/deck.js", HTTP_GET, handleDeckJs);
  server.on("/api/deck/icons", HTTP_GET, handleIconsStatus);
  server.on("/api/deck/brand", HTTP_GET, handleBrandStatus);
  server.on("/api/deck/brand", HTTP_POST, handleBrandFinish, portalAuthUpload(handleBrandUpload));
  server.on("/api/deck/brand/remove", HTTP_POST, handleBrandRemove);
  server.on("/cbi.otf", HTTP_GET, []() { handleBrandFile(true); });
  server.on("/cbi.names", HTTP_GET, []() { handleBrandFile(false); });
  server.on("/api/deck/wallpaper", HTTP_GET, handleWallStatus);
  server.on("/api/deck/walls", HTTP_GET, handleWallsStatus);
  server.on("/api/deck/walls/file", HTTP_GET, handleWallsFile);
  server.on("/api/deck/walls/fx", HTTP_GET, handleWallsFx);
  server.on("/api/deck/walls/fx", HTTP_POST, handleWallsFx);
  server.on("/api/deck/walls", HTTP_POST, handleWallFinish, portalAuthUpload(handleWallUpload));
  server.on("/api/deck/walls/delete", HTTP_POST, handleWallsDelete);
  server.on("/api/deck/photos", HTTP_GET, handlePhotos);
  server.on("/api/deck/photos", HTTP_POST, handlePhotoFinish, portalAuthUpload(handlePhotoUpload));
  server.on("/api/deck/photos/delete", HTTP_POST, handlePhotoDelete);
  server.on("/api/deck/walls/show", HTTP_POST, handleWallsShow);
  server.on("/api/deck/walls/next", HTTP_POST, handleWallsNext);
  server.on("/api/deck/daily", HTTP_GET, handleDailyStatus);
  server.on("/api/deck/daily/run", HTTP_POST, handleDailyRun);
  server.on("/api/deck/wallpaper/remove", HTTP_POST, handleWallRemove);
  server.on("/api/deck/bench", HTTP_POST, handleDeckBench);
  server.on("/api/deck/perf", HTTP_GET, handlePerf);
  server.on("/api/deck/cpu", HTTP_GET, handleCpu);
  server.on("/api/debug/anim", HTTP_GET, handleDebugAnimGet);
  server.on("/api/debug/anim", HTTP_POST, handleDebugAnimPost);
  server.on("/api/deck/weather-preview", HTTP_POST, handleWeatherPreview);
  server.on("/api/deck/weather", HTTP_GET, handleWeatherStatus);
  server.on("/api/deck/frame", HTTP_GET, handleFrameGet);
  server.on("/api/deck/frame", HTTP_POST, handleFramePost);
  server.on("/api/deck/prefs", HTTP_POST, handleDeckPrefs);
  server.on("/api/deck/icons", HTTP_POST, handleIconsFinish, portalAuthUpload(handleIconsUpload));
  server.on("/api/deck/tweenicons", HTTP_GET, handleTweenStatus);
  server.on("/api/deck/tweenicons", HTTP_POST, handleTweenFinish, portalAuthUpload(handleTweenUpload));
  server.on("/mdi.ttf", HTTP_GET, handleIconsFont);
  server.on("/tweenicons.pack", HTTP_GET, handleTweenPack);
  server.on("/api/deck", HTTP_GET, handleDeckGet);
  server.on("/api/deck", HTTP_POST, handleDeckPost);
  server.on("/api/ha/status", HTTP_GET, handleHaStatus);
  server.on("/api/printers", HTTP_GET, handlePrintersGet);
  server.on("/api/printers/ha", HTTP_GET, handlePrintersHa);
  server.on("/api/printers/secret", HTTP_POST, handlePrinterSecret);
  server.on("/api/ha/config", HTTP_POST, handleHaConfig);
  server.on("/api/ha/forget", HTTP_POST, handleHaForget);
  server.on("/api/ha/home", HTTP_GET, handleHaHome);
  server.on("/api/ha/entities", HTTP_GET, handleHaEntities);
  server.on("/api/update", HTTP_GET, handleUpdateGet);
  server.on("/api/update/install", HTTP_POST, handleUpdateInstall);
  server.on("/api/update/previous", HTTP_POST, handleUpdatePrevious);
  server.on("/api/update/layout", HTTP_GET, handleUpdateLayout);
  server.on("/ota/upload", HTTP_POST, handleOtaFinish, portalAuthUpload(handleOtaUpload));

  portalAuthBegin(server);
  const char* headers[] = { "X-MD5", "Content-Type", "Cookie" };
  server.collectHeaders(headers, 3);

  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("Web server started on :80");
}

void handleWebServer() {
  portalAuthTick();
  if (!otaActivated) server.handleClient();
  // Parsing can fail after a file ends without calling the finish handler.
  if (wallParts) {
    wallUploadCleanup();
    wallParts = 0;
    wallComplete = false;
    wallError = "";
  }
  if (photoParts) photoUploadCleanup();
  if (brandParts) brandUploadCleanup();
  if (tweenParts) tweenUploadCleanup();
  if (installVersion.length()) installRelease();
  if (coprocTakeRequest() && !otaActivated) installCoproc();
  // A failed update shows its error for a moment, then the previous screen.
  if (otaFailedAt && millis() - otaFailedAt > 4000) {
    otaFailedAt = 0;
    if (getScreenState() == SCREEN_OTA_UPDATE) setScreenState(otaPrevScreen);
  }
  if (restartAt != 0 && millis() >= restartAt) {
    Serial.println("Rebooting...");
    Serial.flush();
    if (eraseWifiAtRestart) {
      WiFi.disconnect(true, true);
      delay(50);
    }
    fwConfirm();
    ESP.restart();
  }
}
