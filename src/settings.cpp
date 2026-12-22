#include "settings.h"
#include "config.h"
#include "led.h"       // sanitizeLedPin()
#include "haptic.h"    // sanitizeHapticPin()
#include "encoder.h"
#include "audio.h"     // audioVolumeFromLinear()
#include <Preferences.h>

char wifiSSID[33] = "";
char wifiPass[65] = "";
uint8_t brightness = 200;
DisplaySettings dispSettings;
NetworkSettings netSettings;
uint8_t timeSource = TIME_SRC_NTP;
BacklightSettings backlightSettings;
LedSettings ledSettings;
AdvancedSettings advSettings = {};
PresenceSettings presenceSettings;
HapticSettings hapticSettings;
TofSettings tofSettings;
TempHumSettings tempHumSettings;
#if BOARD_HAS_ENCODER
EncoderSettings defaultEncoderSettings(size_t i) {
  EncoderSettings s;
  if (i == 1) s.popupY = 70;
  return s;
}

EncoderSettings encoderSettings[ENCODER_COUNT] = {defaultEncoderSettings(0), defaultEncoderSettings(1)};
EncoderPopupSettings encoderPopupSettings;
#endif
AudioSettings audioSettings;
AgentSettings agentSettings;
PrinterSettings printerSettings;

bool validFrameEvery(int minutes) {
  return minutes == 1 || minutes == 2 || minutes == 5 || minutes == 10 || minutes == 15 || minutes == 30;
}

static Preferences prefs;
static const uint8_t BACKLIGHT_SETTINGS_VERSION = 1;
static const uint8_t LED_SETTINGS_VERSION = 2;

#if BOARD_HAS_ENCODER
struct EncoderKeys {
  const char *on, *a, *b, *key, *reverse, *mode, *step, *counts, *popup, *edge, *entity;
};

static constexpr EncoderKeys encoderKeys[ENCODER_COUNT] = {
  {"enc0on", "enc0a", "enc0b", "enc0key", "enc0rev", "enc0mode", "enc0step", "enc0cnt", "enc0y", "enc0edge", "enc0id"},
  {"enc1on", "enc1a", "enc1b", "enc1key", "enc1rev", "enc1mode", "enc1step", "enc1cnt", "enc1y", "enc1edge", "enc1id"},
};

static void sanitizeEncoderPopups() {
  EncoderPopupSettings& p = encoderPopupSettings;
  const EncoderPopupSettings defaults;
  if (p.style > ENCODER_POPUP_CARD) p.style = defaults.style;
  if (p.size > 2) p.size = defaults.size;
  p.opacity = constrain(p.opacity, 40, 100);
  p.speed = constrain(p.speed, 50, 200);
  p.holdMs = constrain(p.holdMs, 800, 4000);
  if (p.anim > ENCODER_POPUP_POP) p.anim = defaults.anim;
  if (p.accentColor > 0xFFFFFF) p.accentColor = defaults.accentColor;
  for (EncoderSettings& s : encoderSettings)
    if (s.edge > 1) s.edge = 0;
}

static void loadEncoders() {
  EncoderPopupSettings p;
  p.style = prefs.getUChar("encPopStyle", p.style);
  p.size = prefs.getUChar("encPopSize", p.size);
  p.opacity = prefs.getUChar("encPopOpa", p.opacity);
  p.speed = prefs.getUChar("encPopSpeed", p.speed);
  p.holdMs = prefs.getUShort("encPopHold", p.holdMs);
  p.anim = prefs.getUChar("encPopAnim", p.anim);
  p.entityColor = prefs.getBool("encPopEntity", p.entityColor);
  p.accentColor = prefs.getUInt("encPopAccent", p.accentColor);
  encoderPopupSettings = p;
  for (size_t i = 0; i < ENCODER_COUNT; i++) {
    const EncoderKeys& k = encoderKeys[i];
    EncoderSettings s = defaultEncoderSettings(i);
    s.enabled = prefs.getBool(k.on, s.enabled);
    s.pinA = prefs.getUChar(k.a, s.pinA);
    s.pinB = prefs.getUChar(k.b, s.pinB);
    s.pinKey = prefs.getUChar(k.key, s.pinKey);
    s.reverse = prefs.getBool(k.reverse, s.reverse);
    s.mode = prefs.getUChar(k.mode, s.mode);
    s.stepPct = prefs.getUChar(k.step, s.stepPct);
    s.countsPerDetent = prefs.getUChar(k.counts, s.countsPerDetent);
    s.popupY = prefs.getUChar(k.popup, s.popupY);
    s.edge = prefs.getUChar(k.edge, s.edge);
    if (prefs.isKey(k.entity)) prefs.getString(k.entity, s.entity, sizeof(s.entity));
    encoderSettings[i] = s;
  }
  sanitizeEncoderPopups();
}

static void saveEncoders() {
  sanitizeEncoderPopups();
  const EncoderPopupSettings& p = encoderPopupSettings;
  prefs.putUChar("encPopStyle", p.style);
  prefs.putUChar("encPopSize", p.size);
  prefs.putUChar("encPopOpa", p.opacity);
  prefs.putUChar("encPopSpeed", p.speed);
  prefs.putUShort("encPopHold", p.holdMs);
  prefs.putUChar("encPopAnim", p.anim);
  prefs.putBool("encPopEntity", p.entityColor);
  prefs.putUInt("encPopAccent", p.accentColor);
  for (size_t i = 0; i < ENCODER_COUNT; i++) {
    const EncoderKeys& k = encoderKeys[i];
    const EncoderSettings& s = encoderSettings[i];
    prefs.putBool(k.on, s.enabled);
    prefs.putUChar(k.a, s.pinA);
    prefs.putUChar(k.b, s.pinB);
    prefs.putUChar(k.key, s.pinKey);
    prefs.putBool(k.reverse, s.reverse);
    prefs.putUChar(k.mode, s.mode);
    prefs.putUChar(k.step, s.stepPct);
    prefs.putUChar(k.counts, s.countsPerDetent);
    prefs.putUChar(k.popup, s.popupY);
    prefs.putUChar(k.edge, s.edge);
    prefs.putString(k.entity, s.entity);
  }
}
#endif

// ---------------------------------------------------------------------------
//  StatNode migration
// ---------------------------------------------------------------------------
// StatNode's display blob, only to read rotation and the metric scales from a
// device that ran it. Must stay byte-identical to StatNode 1.3.0.
struct LegacyGaugeColors {
  uint16_t arc, label, value;
};
struct LegacyDisplaySettings {
  uint8_t  rotation;
  uint16_t bgColor, trackColor, progressBarColor;
  bool     animatedBar, smallLabels, invertColors, cydPanelClassic, pongClock;
  uint16_t tempScaleMax, powerScaleW;
  uint8_t  gaugeSmoothing;
  uint16_t warnColor;
  uint8_t  warnThresholdPct;
  uint16_t clockTimeColor, clockDateColor;
  bool     hideClockDate;
  LegacyGaugeColors progress, gauge;
};

// StatNode face, clock, touch pad and theme keys TouchDeck does not use.
static const char* const kLegacyKeys[] = {
  "disp", "gauges", "labels", "gauges1", "labels1", "gauges2", "labels2",
  "pages", "touch", "theme", "style", "facever", "layout", "surface",
  "duobands", "duorows", "clockface", "sparks", "chartsm", "glasstheme",
  "glossa", "glossbow", "chartfill",
};

// Called with prefs open read-write when no "rot" key exists yet.
static void migrateFromStatNode() {
  if (prefs.getBytesLength("disp") == sizeof(LegacyDisplaySettings)) {
    LegacyDisplaySettings old;
    prefs.getBytes("disp", &old, sizeof(old));
    dispSettings.rotation = old.rotation & 3;
    dispSettings.tempScaleMax = old.tempScaleMax;
    dispSettings.powerScaleW = old.powerScaleW;
    dispSettings.warnThresholdPct = old.warnThresholdPct;
    Serial.println("Settings: display settings taken over from StatNode");
  }
  // "rot" marks the migration done, so it is written last and the legacy keys
  // go only after every new key is stored.
  const bool ok = prefs.putUShort("tscale", dispSettings.tempScaleMax) &&
                  prefs.putUShort("pscale", dispSettings.powerScaleW) &&
                  prefs.putUChar("warnpct", dispSettings.warnThresholdPct) &&
                  prefs.putUChar("rot", dispSettings.rotation);
  if (!ok) return;
  for (const char* key : kLegacyKeys)
    if (prefs.isKey(key)) prefs.remove(key);
}

// ---------------------------------------------------------------------------
//  Defaults
// ---------------------------------------------------------------------------
bool validDailyMax(int count) {
  return count == 50 || count == 100 || count == 200 || count == 500;
}

bool validWallEvery(int minutes) {
  return minutes == 0 || minutes == 1 || minutes == 2 || minutes == 5 ||
         minutes == 10 || minutes == 15 || minutes == 30 || minutes == 60;
}

void defaultDisplaySettings(DisplaySettings& ds) {
  ds.rotation         = 1;   // landscape
  ds.tempScaleMax     = GAUGE_TEMP_SCALE_DEFAULT;
  ds.powerScaleW      = GAUGE_POWER_SCALE_DEFAULT;
  ds.warnThresholdPct = 90;
  ds.theme            = THEME_MIDNIGHT;
  ds.glassTint        = 40;
  ds.glassBlur        = 12;
  ds.glassDim         = 15;
  ds.glassEdge        = 0;
  ds.glassBend        = 22;
  ds.glassOn          = 80;
  ds.wallEvery        = 5;
  ds.wallOrder        = 0;
  ds.wallDaily        = false;
  ds.wallSource       = 0;
  ds.wallFollow       = true;
  ds.nightWall        = 0;
  ds.nightBy          = 0;
  ds.nightFromMin     = 19 * 60;
  ds.nightToMin       = 7 * 60;
  ds.sdCard           = false;
  ds.dailyMax         = 100;
  ds.dailyHour        = 3;
  ds.dailyOrient      = 0;
  ds.dailyCount       = 12;
  ds.glassAutoText    = false;
  ds.smoothCharts     = true;
  ds.printerFx        = true;
  ds.tileFx           = 0;
  ds.fxTouch = ds.fxToggle = ds.fxPage = ds.fxCard = 0;
}

void defaultBacklightSettings(BacklightSettings& bs) {
  memset(&bs, 0, sizeof(bs));
  bs.version = BACKLIGHT_SETTINGS_VERSION;
  bs.nightBrightness = 32;
  bs.nightStartMinute = 22 * 60;
  bs.nightEndMinute = 7 * 60;
}

void defaultLedSettings(LedSettings& ls) {
  ls.version = LED_SETTINGS_VERSION;
  ls.enabled = 0;
  ls.pin = LED_DEFAULT_PIN;
  ls.brightness = 160;
  ls.nightEnabled = 1;
  ls.nightBrightness = 24;
  ls.followDisplay = 1;
  ls.offlineOff = 0;
  ls.nightStartMinute = 22 * 60;
  ls.nightEndMinute = 7 * 60;
}

void defaultNetworkSettings(NetworkSettings& ns) {
  memset(&ns, 0, sizeof(ns));
  ns.useDHCP = true;
  ns.showIPAtStartup = true;
  ns.use24h = true;
  ns.mdnsEnabled = true;
  sanitizeHostname("touchdeck", ns.hostname, sizeof(ns.hostname));
}

// ToF pins: enabled needs two distinct allowed pins. Needs ledPinAllowed()
// from led.h; called on load and before every NVS write.
static void sanitizeTofPins() {
  if (tofSettings.sdaPin == tofSettings.sclPin) tofSettings.sclPin = 0;
  if (!tofSettings.enabled) return;  // a stored pin is just a remembered choice
  if (tofSettings.sdaPin == 0 || tofSettings.sclPin == 0 || tofSettings.sdaPin == tofSettings.sclPin ||
      !ledPinAllowed(tofSettings.sdaPin) || !ledPinAllowed(tofSettings.sclPin)) {
    Serial.println("ToF: GPIOs not allowed on this board, disabling");
    tofSettings.enabled = false;
  }
}

// Optional temperature/humidity sensor: enabled needs a nonzero allowed pin.
// Needs ledPinAllowed() from led.h; called on load and before every NVS write.
static void sanitizeThsPin() {
  if (tempHumSettings.model > 1) tempHumSettings.model = 0;
  if (!tempHumSettings.enabled) return;  // a stored pin is just a remembered choice
  if (tempHumSettings.pin == 0 || !ledPinAllowed(tempHumSettings.pin)) {
    Serial.println("THS: GPIO not allowed on this board, disabling");
    tempHumSettings.enabled = false;
  }
}

// ---------------------------------------------------------------------------
//  Persistence. Blobs are taken only when size (and version) match.
// ---------------------------------------------------------------------------
static uint16_t clampScale(uint16_t v, uint16_t def) { return v ? v : def; }

void loadSettings() {
  defaultDisplaySettings(dispSettings);
  defaultNetworkSettings(netSettings);
  defaultBacklightSettings(backlightSettings);
  defaultLedSettings(ledSettings);

  prefs.begin(NVS_NAMESPACE, false);
  // New installs start in Glass without the top bar; a stored network or old settings mean an upgrade.
  const bool fresh = !prefs.isKey("rot") && !prefs.isKey("disp") && !prefs.isKey("ssid");
  if (!prefs.isKey("rot")) {
    migrateFromStatNode();
  } else {
    dispSettings.rotation = prefs.getUChar("rot", dispSettings.rotation) & 3;
    dispSettings.tempScaleMax = prefs.getUShort("tscale", dispSettings.tempScaleMax);
    dispSettings.powerScaleW = prefs.getUShort("pscale", dispSettings.powerScaleW);
    dispSettings.warnThresholdPct = prefs.getUChar("warnpct", dispSettings.warnThresholdPct);
  }
  if (fresh) {
    prefs.putUChar("theme", THEME_GLASS);  // after the migration, which removes StatNode's "theme"
    prefs.putUChar("gon", 50);             // "on" tiles let the wallpaper through; older decks keep 80
    // No top bar either: the start page has its own clock.
    Preferences ui;
    if (ui.begin("deckui", false)) {
      ui.putBool("hdr", false);
      ui.putBool("claim", true);  // the first connection checks that the hostname is free
      ui.putBool("setup", true);  // the portal opens its setup guide
      ui.putBool("dmfit", true);  // see fitLimit() in deck_daily.cpp
      ui.end();
    }
  }
  dispSettings.theme = prefs.getUChar("theme", THEME_MIDNIGHT);
  if (dispSettings.theme > THEME_GLASS) dispSettings.theme = THEME_MIDNIGHT;
  timeSource = prefs.getUChar("tsrc", TIME_SRC_NTP) == TIME_SRC_HA ? TIME_SRC_HA : TIME_SRC_NTP;
  dispSettings.glassTint = min<uint8_t>(prefs.getUChar("gtint", dispSettings.glassTint), 90);
  dispSettings.glassBlur = min<uint8_t>(prefs.getUChar("gblur", dispSettings.glassBlur), 24);
  dispSettings.glassDim = min<uint8_t>(prefs.getUChar("gdim", dispSettings.glassDim), 60);
  dispSettings.glassEdge = min<uint8_t>(prefs.getUChar("gedge", dispSettings.glassEdge), 1);
  dispSettings.glassBend = min<uint8_t>(prefs.getUChar("gbend", dispSettings.glassBend), 44);
  dispSettings.glassOn = constrain(prefs.getUChar("gon", dispSettings.glassOn), 20, 100);
  dispSettings.wallEvery = prefs.getUChar("wevery", 5);
  if (!validWallEvery(dispSettings.wallEvery)) dispSettings.wallEvery = 5;
  dispSettings.wallOrder = min<uint8_t>(prefs.getUChar("worder", 0), 1);
  dispSettings.wallSource = prefs.isKey("wsrc") ? min<uint8_t>(prefs.getUChar("wsrc", 0), 3)
                                               : prefs.getBool("wdaily", false) ? 1 : 0;
  dispSettings.wallDaily = wallSourceDaily(dispSettings.wallSource);
  dispSettings.wallFollow = prefs.getBool("wfollow", true);
  dispSettings.nightWall = min<uint8_t>(prefs.getUChar("wnight", 0), 6);
  dispSettings.nightBy = min<uint8_t>(prefs.getUChar("wnby", 0), 1);
  dispSettings.nightFromMin = min<uint16_t>(prefs.getUShort("wnfrom", 19 * 60), 1439);
  dispSettings.nightToMin = min<uint16_t>(prefs.getUShort("wnto", 7 * 60), 1439);
  dispSettings.sdCard = prefs.getBool("sdon", false);
  dispSettings.dailyMax = prefs.getUShort("dmax", 100);
  if (!validDailyMax(dispSettings.dailyMax)) dispSettings.dailyMax = 100;
  dispSettings.dailyHour = min<uint8_t>(prefs.getUChar("dhour", 3), 23);
  dispSettings.dailyOrient = min<uint8_t>(prefs.getUChar("dorient", 0), 2);
  dispSettings.dailyCount = constrain(prefs.getUChar("dcount", 12), 1, DAILY_MAX_COUNT);
  dispSettings.glassAutoText = prefs.getBool("gauto", false);
  dispSettings.smoothCharts = prefs.getBool("smooth", true);
  dispSettings.printerFx = prefs.getBool("prnfx", true);
  dispSettings.tileFx = min<uint8_t>(prefs.getUChar("tilefx", 0), 5);
  dispSettings.fxTouch = min<uint8_t>(prefs.getUChar("fxtouch", 0), 4);
  dispSettings.fxToggle = min<uint8_t>(prefs.getUChar("fxtoggle", 0), 5);
  dispSettings.fxPage = min<uint8_t>(prefs.getUChar("fxpage", 0), 5);
  dispSettings.fxCard = min<uint8_t>(prefs.getUChar("fxcard", 0), 3);
  advSettings.printers = prefs.getBool("prn", false);
  advSettings.featHa = prefs.getBool("fha", true);
  advSettings.featPc = prefs.getBool("fpc", true);
  advSettings.featAgent = prefs.getBool("fag", true);
  advSettings.weather60 = prefs.getBool("wx60", false);
  advSettings.charts60 = prefs.getBool("ch60", false);
  advSettings.clock60 = prefs.getBool("clk60", false);
  advSettings.smoothDisplay = prefs.getBool("smoothDsp", false);
  printerSettings.errors = prefs.getBool("perr", true);
  printerSettings.errorsAll = prefs.getBool("perrall", false);
  printerSettings.errorWake = prefs.getBool("pwake", true);
  printerSettings.follow = prefs.getBool("pfollow", false);
  printerSettings.followTurnS = printerTurnClamp(prefs.getUShort("pturn", 0));
  printerSettings.followBackMin = min<uint8_t>(prefs.getUChar("pback", 0), PRN_BACK_MAX);
  printerSettings.coolAlert = prefs.getBool("pcool", true);
  printerSettings.coolTemp = constrain(prefs.getUChar("pcoolt", 35), PRN_COOL_MIN, PRN_COOL_MAX);
  printerSettings.kwhPrice = prefs.isKey("pkwh") ? prefs.getFloat("pkwh", 0) : 0;  // getFloat logs a missing key
  if (!isfinite(printerSettings.kwhPrice) || printerSettings.kwhPrice < 0) printerSettings.kwhPrice = 0;
  if (prefs.isKey("pcur")) prefs.getString("pcur", printerSettings.currency, sizeof(printerSettings.currency));
  if (prefs.getBytesLength("net") == sizeof(NetworkSettings))
    prefs.getBytes("net", &netSettings, sizeof(NetworkSettings));
  if (prefs.getBytesLength("backlight") == sizeof(BacklightSettings)) {
    BacklightSettings stored;
    prefs.getBytes("backlight", &stored, sizeof(stored));
    if (stored.version == BACKLIGHT_SETTINGS_VERSION) backlightSettings = stored;
  }
  const size_t ledLen = prefs.getBytesLength("led");
  if (ledLen == sizeof(LedSettings)) {
    LedSettings stored;
    prefs.getBytes("led", &stored, sizeof(stored));
    if (stored.version == LED_SETTINGS_VERSION) ledSettings = stored;
  } else if (ledLen == offsetof(LedSettings, nightStartMinute)) {
    // v1 dimmed only inside the backlight's schedule: take its times and switch.
    LedSettings stored = ledSettings;
    prefs.getBytes("led", &stored, ledLen);
    if (stored.version == 1) {
      stored.version = LED_SETTINGS_VERSION;
      stored.nightStartMinute = backlightSettings.nightStartMinute;
      stored.nightEndMinute = backlightSettings.nightEndMinute;
      if (!backlightSettings.nightEnabled) stored.nightEnabled = 0;
      ledSettings = stored;
    }
  }
  prefs.getString("ssid", wifiSSID, sizeof(wifiSSID));
  prefs.getString("pass", wifiPass, sizeof(wifiPass));
  brightness = prefs.getUChar("bright", 200);
  presenceSettings.sleepMin = min<uint16_t>(prefs.getUShort("psleep", 0), 1440);
  presenceSettings.dimPct = min<uint8_t>(prefs.getUChar("pdim", 0), 100);
  presenceSettings.nightDimPct = prefs.getUChar("pndim", NIGHT_DIM_SAME);
  if (presenceSettings.nightDimPct > 100) presenceSettings.nightDimPct = NIGHT_DIM_SAME;
  presenceSettings.pc = prefs.getBool("ppc", false);
  presenceSettings.printing = prefs.getBool("pprint", false);
  presenceSettings.frame = prefs.getBool("pframe", false);
  presenceSettings.frameEvery = prefs.getUChar("pfevery", 5);
  if (!validFrameEvery(presenceSettings.frameEvery)) presenceSettings.frameEvery = 5;
  presenceSettings.frameClock = prefs.getBool("pfclock", true);
  presenceSettings.frameCorner = min<uint8_t>(prefs.getUChar("pfcorner", 0), 3);
  presenceSettings.frameLarge = prefs.getBool("pflarge", false);
  presenceSettings.frameWeather = prefs.getBool("pfwx", false);
  presenceSettings.frameAnim = prefs.getBool("pfanim", true);
  presenceSettings.frameSource = min<uint8_t>(prefs.getUChar("pfsrc", 0), 4);
  presenceSettings.wakePage = prefs.getString("pwake", "");
  presenceSettings.page = prefs.getBool("ppage", false);
  presenceSettings.pageId = prefs.getString("ppageid", "");
  presenceSettings.nightWake = prefs.getBool("pnwake", false);
  presenceSettings.nightWakeLevel = prefs.getUChar("pnwlvl", 128);
  hapticSettings.enabled = prefs.getBool("hapon", false);
  hapticSettings.pin = prefs.getUChar("happin", 0);
  hapticSettings.strength = constrain(prefs.getUChar("hapstr", 100), HAPTIC_MIN_STRENGTH, 100);
  hapticSettings.pulseMs = constrain(prefs.getUChar("hapms", 40), HAPTIC_MIN_MS, HAPTIC_MAX_MS);
  tofSettings.enabled = prefs.getBool("tofEn", false);
  tofSettings.sdaPin = prefs.getUChar("tofSda", tofSettings.sdaPin);
  tofSettings.sclPin = prefs.getUChar("tofScl", tofSettings.sclPin);
  tempHumSettings.enabled = prefs.getBool("thsEn", false);
  tempHumSettings.pin = prefs.getUChar("thsPin", tempHumSettings.pin);
  tempHumSettings.model = prefs.getUChar("thsModel", 0);
#if BOARD_HAS_ENCODER
  loadEncoders();
#endif
  audioSettings.enabled = prefs.getBool("audon", false);
  // "audvol" held the old linear volume, "audvdb" the dB scale.
  audioSettings.volume = prefs.isKey("audvdb") ? min<uint8_t>(prefs.getUChar("audvdb"), 100)
                                               : audioVolumeFromLinear(prefs.getUChar("audvol", 70));
  audioSettings.nightMute = prefs.getBool("audnight", true);
  audioSettings.click = prefs.getBool("audclk", false);
  audioSettings.finished = prefs.getBool("audfin", true);
  audioSettings.error = prefs.getBool("auderr", true);
  audioSettings.cooled = prefs.getBool("audcool", true);
  audioSettings.timer = prefs.getBool("audtim", true);
  audioSettings.wakeMs = min<uint16_t>(prefs.getUShort("audwake", BOARD_AUDIO_WAKE_MS), AUDIO_WAKE_MAX_MS);
  audioSettings.keepOnMs = constrain(prefs.getUInt("audkeep", BOARD_AUDIO_KEEP_ON_MS), AUDIO_KEEP_ON_MIN_MS,
                                     AUDIO_KEEP_ON_MAX_MS);
  // isKey first: getString logs a missing key.
  if (prefs.isKey("audffin")) prefs.getString("audffin", audioSettings.fileFinished, AUDIO_FILE_LEN);
  if (prefs.isKey("audferr")) prefs.getString("audferr", audioSettings.fileError, AUDIO_FILE_LEN);
  if (prefs.isKey("audfcool")) prefs.getString("audfcool", audioSettings.fileCooled, AUDIO_FILE_LEN);
  if (prefs.isKey("audftim")) prefs.getString("audftim", audioSettings.fileTimer, AUDIO_FILE_LEN);
  agentSettings.enabled = prefs.getBool("agon", false);
  agentSettings.backend = min<uint8_t>(prefs.getUChar("agback", AGENT_BACKEND_XIAOZHI), AGENT_BACKEND_HA);
  if (prefs.isKey("agpipe")) prefs.getString("agpipe", agentSettings.pipeline, AGENT_PIPELINE_LEN);
  if (prefs.isKey("agurl")) prefs.getString("agurl", agentSettings.url, AGENT_URL_LEN);
  if (prefs.isKey("agtok")) prefs.getString("agtok", agentSettings.token, AGENT_TOKEN_LEN);
  agentSettings.pga = min<uint8_t>(prefs.getUChar("agpga", 12), AGENT_PGA_MAX);
  agentSettings.boostDb = min<uint8_t>(prefs.getUChar("agboost", 6), AGENT_BOOST_MAX);
  if (prefs.isKey("agcid")) prefs.getString("agcid", agentSettings.clientId, sizeof(agentSettings.clientId));
  agentSettings.endPauseMs = constrain(prefs.getUShort("agpause", 1100), AGENT_PAUSE_MIN_MS, AGENT_PAUSE_MAX_MS);
  agentSettings.idleSec = constrain(prefs.getUChar("agidle", 8), AGENT_IDLE_MIN_S, AGENT_IDLE_MAX_S);
  agentSettings.chimes = prefs.getBool("agchime", true);
  // Entity ids, comma-separated.
  const String ids = prefs.getString("pent", "");
  for (size_t i = 0, from = 0; i < MAX_PRESENCE_ENTITIES && from < ids.length(); i++) {
    int comma = ids.indexOf(',', from);
    if (comma < 0) comma = ids.length();
    presenceSettings.entities[i] = ids.substring(from, comma);
    from = comma + 1;
  }
  prefs.end();

  dispSettings.tempScaleMax = clampScale(dispSettings.tempScaleMax, GAUGE_TEMP_SCALE_DEFAULT);
  dispSettings.powerScaleW = clampScale(dispSettings.powerScaleW, GAUGE_POWER_SCALE_DEFAULT);
  if (dispSettings.warnThresholdPct > 100) dispSettings.warnThresholdPct = 90;
  backlightSettings.nightEnabled = backlightSettings.nightEnabled ? 1 : 0;
  if (backlightSettings.nightStartMinute >= 24 * 60) backlightSettings.nightStartMinute = 22 * 60;
  if (backlightSettings.nightEndMinute >= 24 * 60) backlightSettings.nightEndMinute = 7 * 60;
  netSettings.hostname[sizeof(netSettings.hostname) - 1] = '\0';
  netSettings.timezoneStr[sizeof(netSettings.timezoneStr) - 1] = '\0';
  sanitizeLedPin();
  sanitizeHapticPin();
  sanitizeTofPins();
  sanitizeThsPin();
#if BOARD_HAS_ENCODER
  sanitizeEncoderSettings();
#endif
}

void saveSettings() {
  sanitizeLedPin();
  sanitizeHapticPin();
  sanitizeTofPins();
  sanitizeThsPin();
#if BOARD_HAS_ENCODER
  sanitizeEncoderSettings();
#endif
  prefs.begin(NVS_NAMESPACE, false);
  prefs.putUChar("rot", dispSettings.rotation);
  prefs.putUShort("tscale", dispSettings.tempScaleMax);
  prefs.putUShort("pscale", dispSettings.powerScaleW);
  prefs.putUChar("warnpct", dispSettings.warnThresholdPct);
  prefs.putUChar("theme", dispSettings.theme);
  prefs.putUChar("tsrc", timeSource);
  prefs.putUChar("gtint", dispSettings.glassTint);
  prefs.putUChar("gblur", dispSettings.glassBlur);
  prefs.putUChar("gdim", dispSettings.glassDim);
  prefs.putUChar("gedge", dispSettings.glassEdge);
  prefs.putUChar("gbend", dispSettings.glassBend);
  prefs.putUChar("gon", dispSettings.glassOn);
  prefs.putUChar("wevery", dispSettings.wallEvery);
  prefs.putUChar("worder", dispSettings.wallOrder);
  prefs.putBool("wdaily", wallSourceDaily(dispSettings.wallSource));
  prefs.putUChar("wsrc", dispSettings.wallSource);
  prefs.putBool("wfollow", dispSettings.wallFollow);
  prefs.putUChar("wnight", dispSettings.nightWall);
  prefs.putUChar("wnby", dispSettings.nightBy);
  prefs.putUShort("wnfrom", dispSettings.nightFromMin);
  prefs.putUShort("wnto", dispSettings.nightToMin);
  prefs.putBool("sdon", dispSettings.sdCard);
  prefs.putUShort("dmax", dispSettings.dailyMax);
  prefs.putUChar("dhour", dispSettings.dailyHour);
  prefs.putUChar("dorient", dispSettings.dailyOrient);
  prefs.putUChar("dcount", dispSettings.dailyCount);
  prefs.putBool("gauto", dispSettings.glassAutoText);
  prefs.putBool("smooth", dispSettings.smoothCharts);
  prefs.putBool("prnfx", dispSettings.printerFx);
  prefs.putUChar("tilefx", dispSettings.tileFx);
  prefs.putUChar("fxtouch", dispSettings.fxTouch);
  prefs.putUChar("fxtoggle", dispSettings.fxToggle);
  prefs.putUChar("fxpage", dispSettings.fxPage);
  prefs.putUChar("fxcard", dispSettings.fxCard);
  prefs.putBool("prn", advSettings.printers);
  prefs.putBool("fha", advSettings.featHa);
  prefs.putBool("fpc", advSettings.featPc);
  prefs.putBool("fag", advSettings.featAgent);
  prefs.putBool("wx60", advSettings.weather60);
  prefs.putBool("ch60", advSettings.charts60);
  prefs.putBool("clk60", advSettings.clock60);
  prefs.putBool("smoothDsp", advSettings.smoothDisplay);
  prefs.putBool("perr", printerSettings.errors);
  prefs.putBool("perrall", printerSettings.errorsAll);
  prefs.putBool("pwake", printerSettings.errorWake);
  prefs.putBool("pfollow", printerSettings.follow);
  prefs.putUShort("pturn", printerSettings.followTurnS);
  prefs.putUChar("pback", printerSettings.followBackMin);
  prefs.putBool("pcool", printerSettings.coolAlert);
  prefs.putUChar("pcoolt", printerSettings.coolTemp);
  prefs.putFloat("pkwh", printerSettings.kwhPrice);
  prefs.putString("pcur", printerSettings.currency);
  prefs.putBytes("net", &netSettings, sizeof(NetworkSettings));
  prefs.putBytes("backlight", &backlightSettings, sizeof(BacklightSettings));
  prefs.putBytes("led", &ledSettings, sizeof(LedSettings));
  prefs.putString("ssid", wifiSSID);
  prefs.putString("pass", wifiPass);
  prefs.putUChar("bright", brightness);
  prefs.putUShort("psleep", presenceSettings.sleepMin);
  prefs.putUChar("pdim", presenceSettings.dimPct);
  prefs.putUChar("pndim", presenceSettings.nightDimPct);
  prefs.putBool("ppc", presenceSettings.pc);
  prefs.putBool("pprint", presenceSettings.printing);
  prefs.putBool("pframe", presenceSettings.frame);
  prefs.putUChar("pfevery", presenceSettings.frameEvery);
  prefs.putBool("pfclock", presenceSettings.frameClock);
  prefs.putUChar("pfcorner", presenceSettings.frameCorner);
  prefs.putBool("pflarge", presenceSettings.frameLarge);
  prefs.putBool("pfwx", presenceSettings.frameWeather);
  prefs.putBool("pfanim", presenceSettings.frameAnim);
  prefs.putUChar("pfsrc", presenceSettings.frameSource);
  prefs.putString("pwake", presenceSettings.wakePage);
  prefs.putBool("ppage", presenceSettings.page);
  prefs.putString("ppageid", presenceSettings.pageId);
  prefs.putBool("pnwake", presenceSettings.nightWake);
  prefs.putUChar("pnwlvl", presenceSettings.nightWakeLevel);
  prefs.putBool("hapon", hapticSettings.enabled);
  prefs.putUChar("happin", hapticSettings.pin);
  prefs.putUChar("hapstr", hapticSettings.strength);
  prefs.putUChar("hapms", hapticSettings.pulseMs);
  prefs.putBool("tofEn", tofSettings.enabled);
  prefs.putUChar("tofSda", tofSettings.sdaPin);
  prefs.putUChar("tofScl", tofSettings.sclPin);
  prefs.putBool("thsEn", tempHumSettings.enabled);
  prefs.putUChar("thsPin", tempHumSettings.pin);
  prefs.putUChar("thsModel", tempHumSettings.model);
#if BOARD_HAS_ENCODER
  saveEncoders();
#endif
  prefs.putBool("audon", audioSettings.enabled);
  prefs.putUChar("audvdb", audioSettings.volume);
  prefs.putBool("audnight", audioSettings.nightMute);
  prefs.putBool("audclk", audioSettings.click);
  prefs.putBool("audfin", audioSettings.finished);
  prefs.putBool("auderr", audioSettings.error);
  prefs.putBool("audcool", audioSettings.cooled);
  prefs.putBool("audtim", audioSettings.timer);
  prefs.putBool("agon", agentSettings.enabled);
  prefs.putUChar("agback", agentSettings.backend);
  prefs.putString("agpipe", agentSettings.pipeline);
  prefs.putString("agurl", agentSettings.url);
  prefs.putString("agtok", agentSettings.token);
  prefs.putUChar("agpga", agentSettings.pga);
  prefs.putUChar("agboost", agentSettings.boostDb);
  prefs.putString("agcid", agentSettings.clientId);
  prefs.putUShort("agpause", agentSettings.endPauseMs);
  prefs.putUChar("agidle", agentSettings.idleSec);
  prefs.putBool("agchime", agentSettings.chimes);
  prefs.putUShort("audwake", audioSettings.wakeMs);
  prefs.putUInt("audkeep", audioSettings.keepOnMs);
  prefs.putString("audffin", audioSettings.fileFinished);
  prefs.putString("audferr", audioSettings.fileError);
  prefs.putString("audfcool", audioSettings.fileCooled);
  prefs.putString("audftim", audioSettings.fileTimer);
  String ids;
  for (const String& id : presenceSettings.entities)
    if (id.length()) ids += (ids.length() ? "," : "") + id;
  prefs.putString("pent", ids);
  prefs.end();
}

// The setup guide waits on a new install until it is finished, skipped or a backup is restored.
bool setupPending() {
  Preferences ui;
  if (!ui.begin("deckui", true)) return false;
  const bool pending = ui.getBool("setup", false);
  ui.end();
  return pending;
}

void setupDone() {
  Preferences ui;
  if (!ui.begin("deckui", false)) return;
  if (ui.isKey("setup")) ui.remove("setup");
  ui.end();
}

bool factoryResetSettings() {
  // Every NVS namespace the firmware writes: settings, PCs, HA link, deck UI, printers, MQTT, PIN.
  static const char* const kSpaces[] = {NVS_NAMESPACE, "deckpc", "deckha", "deckui", "printers", "deckmqtt", PIN_NAMESPACE};
  bool ok = true;
  for (const char* ns : kSpaces) {
    if (!prefs.begin(ns, false)) {
      ok = false;
      continue;
    }
    ok &= prefs.clear();
    prefs.end();
  }
  return ok;
}

// ---------------------------------------------------------------------------
//  Hostname sanitizer
// ---------------------------------------------------------------------------
void sanitizeHostname(const char* in, char* out, size_t outSize) {
  if (outSize == 0) return;
  size_t j = 0;
  bool lastHyphen = false;
  for (size_t i = 0; in && in[i] && j < outSize - 1; i++) {
    char c = in[i];
    if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
      out[j++] = c;
      lastHyphen = false;
    } else if ((c == '-' || c == ' ' || c == '_') && j > 0 && !lastHyphen) {
      out[j++] = '-';
      lastHyphen = true;
    }
  }
  while (j > 0 && out[j - 1] == '-') j--;
  out[j] = '\0';
  if (j == 0) strlcpy(out, "touchdeck", outSize);
}
