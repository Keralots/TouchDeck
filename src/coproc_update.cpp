// See coproc_update.h.
#include "coproc_update.h"
#include "board.h"
#if defined(BOARD_WIFI_ESP_HOSTED)
#include <WiFi.h>
#include <esp_hosted_host_fw_ver.h>
#include <miniz.h>
#include <algorithm>
#include <memory>
#include <new>
#include "esp32-hal-hosted.h"
#include "fw_update.h"

// Bench builds: DRY_RUN writes nothing, FORCE offers the update whatever the chip runs.
#ifndef COPROC_DRY_RUN
#define COPROC_DRY_RUN 0
#endif
#ifndef COPROC_FORCE
#define COPROC_FORCE COPROC_DRY_RUN
#endif

// coproc/README.md says how to replace the file.
static_assert(ESP_HOSTED_VERSION_MAJOR_1 == 2 && ESP_HOSTED_VERSION_MINOR_1 == 12 && ESP_HOSTED_VERSION_PATCH_1 == 3,
              "coproc/ holds the WiFi chip firmware 2.12.3, the Arduino core wants another version");
extern const uint8_t c6Start[] asm("_binary_coproc_esp32c6_v2_12_3_bin_zz_start");
extern const uint8_t c6End[] asm("_binary_coproc_esp32c6_v2_12_3_bin_zz_end");

namespace {

bool s_dismissed = false;
bool s_requested = false;

struct Version {
  uint32_t a = 0, b = 0, c = 0;
  uint32_t value() const { return ESP_HOSTED_VERSION_VAL(a, b, c); }
  String text() const { return String(a) + "." + b + "." + c; }
};

Version chipVersion() {
  Version v;
  hostedGetSlaveVersion(&v.a, &v.b, &v.c);
  return v;
}

Version hostVersion() {
  Version v;
  hostedGetHostVersion(&v.a, &v.b, &v.c);
  return v;
}

// An ESP image starts with 0xE9 and names its chip at byte 12 (13 = ESP32-C6).
bool isC6Image(const uint8_t* p) { return p[0] == 0xE9 && p[12] == 13 && p[13] == 0; }

// Unpacks the built-in file and hands it to `sink` piece by piece. The packed
// stream ends with a checksum, so true also means the content is intact.
template <typename Sink>
bool unpack(Sink sink) {
  std::unique_ptr<tinfl_decompressor> inf(new (std::nothrow) tinfl_decompressor);
  std::unique_ptr<uint8_t[]> dict(new (std::nothrow) uint8_t[TINFL_LZ_DICT_SIZE]);
  if (!inf || !dict) return false;
  tinfl_init(inf.get());
  const uint8_t* in = c6Start;
  size_t at = 0;
  for (;;) {
    size_t inLen = c6End - in, outLen = TINFL_LZ_DICT_SIZE - at;
    const tinfl_status st = tinfl_decompress(inf.get(), in, &inLen, dict.get(), dict.get() + at, &outLen,
                                             TINFL_FLAG_PARSE_ZLIB_HEADER);
    in += inLen;
    if (outLen && !sink(dict.get() + at, outLen)) return false;
    at = (at + outLen) & (TINFL_LZ_DICT_SIZE - 1);
    if (st == TINFL_STATUS_DONE) return true;
    if (st != TINFL_STATUS_HAS_MORE_OUTPUT) return false;
    delay(1);
  }
}

}  // namespace

bool coprocOutdated() {
  return hostedIsInitialized() && (COPROC_FORCE || chipVersion().value() < hostVersion().value());
}

void coprocVersions(String& installed, String& expected) {
  installed = chipVersion().text();
  expected = hostVersion().text();
}

bool coprocOfferPending() { return !s_dismissed && !fwPending() && coprocOutdated(); }
void coprocOfferDismiss() { s_dismissed = true; }

void coprocRequest() { s_requested = true; }
bool coprocTakeRequest() {
  const bool r = s_requested;
  s_requested = false;
  return r;
}

bool coprocInstall(void (*progress)(uint32_t, uint32_t), String& err) {
  if (!hostedIsInitialized()) {
    err = "The WiFi chip does not answer";
    return false;
  }

  // The whole file is checked before the chip hears of it.
  uint32_t total = 0;
  bool right = true;
  const bool intact = unpack([&](const uint8_t* p, size_t n) {
    if (total == 0) right = n > 16 && isC6Image(p);
    total += n;
    return right;
  });
  if (!intact) {
    err = right ? "The built-in file is damaged" : "The built-in file is not for this WiFi chip";
    return false;
  }
  Serial.printf("WiFi chip update: %u bytes%s\n", (unsigned)total, COPROC_DRY_RUN ? ", DRY RUN" : "");

  if (!COPROC_DRY_RUN && !hostedBeginUpdate()) {
    err = "The WiFi chip refused the update";
    return false;
  }
  constexpr size_t CHUNK = 2048;
  uint32_t done = 0;
  const bool written = unpack([&](uint8_t* p, size_t n) {
    while (n) {
      const size_t k = std::min(n, CHUNK);
      if (COPROC_DRY_RUN) delay(20);
      else if (!hostedWriteUpdate(p, k)) return false;
      p += k;
      n -= k;
      done += k;
      progress(done, total);
      delay(1);
    }
    return true;
  });

  // The chip checks the whole image here and keeps its old one if it is not complete.
  const bool ended = COPROC_DRY_RUN || hostedEndUpdate();
  if (!written || !ended) {
    err = written ? "The WiFi chip rejected the file" : "Writing to the WiFi chip failed";
    return false;
  }
  // It may restart before it answers, so a missing answer proves nothing.
  if (!COPROC_DRY_RUN && !hostedActivateUpdate()) Serial.println("WiFi chip update: no answer to the activation");
  return true;
}

#else

bool coprocOutdated() { return false; }
void coprocVersions(String&, String&) {}
bool coprocOfferPending() { return false; }
void coprocOfferDismiss() {}
void coprocRequest() {}
bool coprocTakeRequest() { return false; }
bool coprocInstall(void (*)(uint32_t, uint32_t), String& err) {
  err = "This board has no WiFi chip of its own";
  return false;
}

#endif  // BOARD_WIFI_ESP_HOSTED
