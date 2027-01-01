#include "fw_update.h"
#include "board.h"
#include "config.h"
#include "deck_config.h"
#include "deck_ui.h"
#include "tls_psram.h"
#include <HTTPClient.h>
#include <LittleFS.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include <memory>
#include <new>

extern const uint8_t CA_BUNDLE_START[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t CA_BUNDLE_END[] asm("_binary_x509_crt_bundle_end");

// The core would confirm a new build before setup(); fwTick() does it instead.
extern "C" bool verifyRollbackLater() { return true; }

namespace {

constexpr uint32_t CONFIRM_MS = 60000;
bool s_pending = false;  // this build is new and not confirmed yet

String noteKey(const esp_partition_t* p) { return String("ver_") + p->label; }

// Arduino builds all carry the same app name and version, only the ELF hash differs.
String noteText(const char* version, const uint8_t* sha) {
  char text[48];
  snprintf(text, sizeof(text), "%s|%02x%02x%02x%02x", version, sha[0], sha[1], sha[2], sha[3]);
  return text;
}

// The other slot's firmware, nullptr when there is none or it is this same
// build. *version stays empty for firmware that left no note (up to 1.8.0).
const esp_partition_t* otherSlot(String& version, bool& failed) {
  const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
  esp_app_desc_t desc;
  if (!p || !Update.canRollBack() || esp_ota_get_partition_description(p, &desc) != ESP_OK) return nullptr;
  if (!memcmp(desc.app_elf_sha256, esp_app_get_description()->app_elf_sha256, sizeof(desc.app_elf_sha256)))
    return nullptr;
  Preferences prefs;
  if (prefs.begin(NVS_NAMESPACE, true)) {
    const String key = noteKey(p);
    const String note = prefs.isKey(key.c_str()) ? prefs.getString(key.c_str()) : String();
    prefs.end();
    const int bar = note.indexOf('|');
    if (bar > 0 && note == noteText(note.substring(0, bar).c_str(), desc.app_elf_sha256))
      version = note.substring(0, bar);
  }
  esp_ota_img_states_t state;
  failed = esp_ota_get_state_partition(p, &state) == ESP_OK &&
           (state == ESP_OTA_IMG_ABORTED || state == ESP_OTA_IMG_INVALID);
  return p;
}

String layoutPath(const String& slot) { return "/layout-" + slot + ".json"; }

}  // namespace

void fwBegin() {
  const esp_partition_t* run = esp_ota_get_running_partition();
  esp_ota_img_states_t state;
  s_pending = esp_ota_get_state_partition(run, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY;
  if (s_pending) Serial.println("Firmware: first start of this build, kept after a minute");
  const String note = noteText(FW_VERSION, esp_app_get_description()->app_elf_sha256);
  Preferences prefs;
  if (!prefs.begin(NVS_NAMESPACE, false)) return;
  const String key = noteKey(run);
  if (!prefs.isKey(key.c_str()) || prefs.getString(key.c_str()) != note) prefs.putString(key.c_str(), note);
  prefs.end();
}

void fwConfirm() {
  if (!s_pending || esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) return;
  s_pending = false;
  Serial.println("Firmware: build confirmed");
}

bool fwPending() { return s_pending; }

void fwTick() {
  static uint32_t since = millis();  // from the first pass: setup() can wait long for WiFi
  if (!s_pending || millis() - since < CONFIRM_MS) return;
  since = millis();
  fwConfirm();
}

void fwKeepLayout() {
  deckClockStyleFlush();
  deckCameraMakeRoom();
  String text, err;
  deck::deckConfigText(text);
  {
    // A layout this build cannot read belongs to another version.
    deck::DeckConfig cfg;
    if (!deck::deckConfigParse(text.c_str(), text.length(), cfg, &err)) return;
  }
  if (!deck::deckFsReady()) return;
  const char* tmp = "/layout.tmp";
  File f = LittleFS.open(tmp, "w");
  if (!f) return;
  size_t want = text.length() + 1;
  want += strlen("{\"version\":\"" FW_VERSION "\",\"deck\":");
  size_t n = f.print("{\"version\":\"" FW_VERSION "\",\"deck\":");
  n += f.print(text);
  n += f.print("}");
  f.close();
  // An older copy stays when this fails; it does not stop the update.
  if (n != want || !LittleFS.rename(tmp, layoutPath(esp_ota_get_running_partition()->label))) {
    LittleFS.remove(tmp);
    Serial.println("Firmware: layout copy not stored");
  }
}

String fwLayoutCopy(const String& slot) {
  if ((slot != "app0" && slot != "app1") || !deck::deckFsReady() || !LittleFS.exists(layoutPath(slot))) return "";
  File f = LittleFS.open(layoutPath(slot), "r");
  return f ? f.readString() : String();
}

void fwStatusJson(JsonObject out) {
  String version;
  bool failed = false;
  if (otherSlot(version, failed)) {
    JsonObject prev = out["previous"].to<JsonObject>();
    prev["version"] = version;
    prev["failed"] = failed;
  }
  JsonArray layouts = out["layouts"].to<JsonArray>();
  for (const char* slot : {"app0", "app1"}) {
    if (!deck::deckFsReady() || !LittleFS.exists(layoutPath(slot))) continue;
    File f = LittleFS.open(layoutPath(slot), "r");
    // The version is the first value of the file.
    f.readStringUntil(':');
    f.read();
    JsonObject o = layouts.add<JsonObject>();
    o["slot"] = slot;
    o["version"] = f.readStringUntil('"');
    o["time"] = (uint32_t)f.getLastWrite();
  }
}

bool fwBootPrevious(String& err) {
  String version;
  bool failed = false;
  const esp_partition_t* p = otherSlot(version, failed);
  if (!p || failed) {
    err = p ? "The previous firmware did not run properly" : "No other firmware on this device";
    return false;
  }
  fwKeepLayout();
  // Verifies the whole image before it changes anything.
  if (esp_ota_set_boot_partition(p) != ESP_OK) {
    err = "The previous firmware is damaged";
    return false;
  }
  return true;
}

const char* fwReleaseSuffix() {
#ifdef BOARD_RELEASE_SUFFIX
  return BOARD_RELEASE_SUFFIX;
#else
  return nullptr;
#endif
}

bool fwInstallRelease(const String& version, const String& sha256, void (*progress)(uint32_t, uint32_t), String& err) {
  String url = "https://github.com/Keralots/TouchDeck/releases/download/v" + version + "/TouchDeck-v" + version +
                     fwReleaseSuffix() + "-ota.bin";
  Serial.printf("Firmware: %s\n", url.c_str());
  tlsPsramInstall();
  NetworkClientSecure tls;
  tls.setHandshakeTimeout(15);
  HTTPClient http;
  http.setConnectTimeout(15000);
  http.setTimeout(15000);
  int code = 0;
  // GitHub sends the file from another host. HTTPClient cannot follow that: the
  // TLS client forgets the CA bundle when it disconnects.
  for (int hop = 0; hop < 3; hop++) {
    tls.setCACertBundle(CA_BUNDLE_START, CA_BUNDLE_END - CA_BUNDLE_START);
    if (!http.begin(tls, url)) {
      err = "Bad address";
      return false;
    }
    code = http.GET();
    if (code != HTTP_CODE_FOUND) break;
    url = http.getLocation();
    http.end();
    tls.stop();
  }
  if (code != HTTP_CODE_OK) {
    char why[80] = "";
    if (code < 0) tls.lastError(why, sizeof(why));
    err = code > 0 ? "GitHub answered " + String(code) : String("GitHub not reachable ") + why;
    http.end();
    return false;
  }
  const int total = http.getSize();
  constexpr int CHUNK = 4096;
  std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[CHUNK]);
  if (!buf || total <= 0 || !Update.begin(total)) {
    err = !buf ? "Not enough memory" : total <= 0 ? "Size unknown" : Update.errorString();
    http.end();
    return false;
  }

  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts(&sha, 0);
  NetworkClient* stream = http.getStreamPtr();
  int done = 0;
  uint32_t last = millis();
  while (stream && done < total && millis() - last < 15000) {
    const int n = stream->read(buf.get(), std::min(total - done, CHUNK));
    if (n <= 0) {
      if (!stream->connected() && !stream->available()) break;
      delay(1);
      continue;
    }
    if (Update.write(buf.get(), n) != (size_t)n) {
      err = Update.errorString();
      break;
    }
    mbedtls_sha256_update(&sha, buf.get(), n);
    done += n;
    last = millis();
    progress(done, total);
  }
  http.end();

  uint8_t hash[32];
  mbedtls_sha256_finish(&sha, hash);
  mbedtls_sha256_free(&sha);
  char hex[65];
  for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", hash[i]);
  if (!err.length() && done < total) err = "Download cut";
  if (!err.length() && !sha256.equalsIgnoreCase(hex)) err = "Wrong checksum";
  if (err.length()) {
    Update.abort();
    return false;
  }
  if (!Update.end()) {
    err = Update.errorString();
    return false;
  }
  return true;
}
