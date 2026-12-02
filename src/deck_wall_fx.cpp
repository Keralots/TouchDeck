// Photo effects stored in a wallpaper JPEG: an APP10 segment "TDFX\0" + JSON.
#include "deck_wall.h"
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <algorithm>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

namespace deck {
namespace {

constexpr uint8_t MARK_APP10 = 0xEA;
constexpr char SIG[] = "TDFX";  // + NUL: 5 bytes
constexpr size_t SIG_LEN = 5, MAX_PAYLOAD = 512;

bool isOurs(const uint8_t* p, size_t n) { return n >= SIG_LEN && !memcmp(p, SIG, SIG_LEN); }

bool parse(const uint8_t* p, size_t n, WallFx& fx) {
  JsonDocument doc;
  if (deserializeJson(doc, (const char*)p + SIG_LEN, n - SIG_LEN)) return false;
  wallFxFromJson(doc.as<JsonVariantConst>(), fx);
  return true;
}

String payload(const WallFx& fx) {
  JsonDocument doc;
  wallFxToJson(fx, doc.to<JsonObject>());
  doc["v"] = 1;
  String s;
  serializeJson(doc, s);
  return s;
}

uint16_t pct(int v) { return (uint16_t)std::min(WALL_FX_PCT_MAX, std::max(WALL_FX_PCT_MIN, v)); }

}  // namespace

void wallFxFromJson(JsonVariantConst j, WallFx& fx) {
  fx = {};
  fx.layers = (j["fx"] | 0) & WALL_FX_LAYERS;
  strlcpy(fx.glow, j["glow"] | "", sizeof(fx.glow));
  JsonArrayConst col = j["col"], amt = j["amt"], spd = j["spd"];
  for (int i = 0; i < WALL_FX_COLORS && i < (int)col.size(); i++) {
    const char* s = col[i] | "";
    char* end;
    const unsigned long v = strtoul(s, &end, 16);
    if (strlen(s) == 6 && !*end) fx.color[i] = v;
  }
  for (int i = 0; i < WALL_FX_N && i < (int)amt.size(); i++) fx.amount[i] = pct(amt[i] | 100);
  for (int i = 0; i < WALL_FX_N && i < (int)spd.size(); i++) fx.speed[i] = pct(spd[i] | 100);
}

// Arrays only when some entry differs from the default, so plain files stay small.
void wallFxToJson(const WallFx& fx, JsonObject j) {
  j["fx"] = fx.layers & WALL_FX_LAYERS;
  j["glow"] = fx.glow;
  const WallFx def;
  if (memcmp(fx.color, def.color, sizeof(def.color))) {
    JsonArray a = j["col"].to<JsonArray>();
    char hex[8];
    for (uint32_t c : fx.color) {
      snprintf(hex, sizeof(hex), "%06lx", (unsigned long)(c & 0xFFFFFF));
      a.add(hex);
    }
  }
  if (memcmp(fx.amount, def.amount, sizeof(def.amount))) {
    JsonArray a = j["amt"].to<JsonArray>();
    for (uint16_t v : fx.amount) a.add(v);
  }
  if (memcmp(fx.speed, def.speed, sizeof(def.speed))) {
    JsonArray a = j["spd"].to<JsonArray>();
    for (uint16_t v : fx.speed) a.add(v);
  }
}

bool wallFxLeftover(const char* name) {
  const size_t n = strlen(name);
  if (n != 16 && n != 15) return false;
  const char* tail = name + 12;
  return (!strcmp(tail, ".old") || !strcmp(tail, ".fx")) && wallValidName(String(name).substring(0, 12));
}

bool wallFxRecover(const String& leftover, const String& jpg) {
  struct stat st;
  if (leftover.endsWith(".old") && stat(jpg.c_str(), &st) != 0) {
    const bool ok = rename(leftover.c_str(), jpg.c_str()) == 0;
    Serial.printf("Wall: effects save was cut short, %s %s\n", ok ? "restored" : "could not restore", jpg.c_str());
    return ok;
  }
  unlink(leftover.c_str());
  return false;
}

bool wallFxRead(const char* path, WallFx& fx) {
  fx = {};
  File f = wallFs().open(path, "r");
  if (!f) return false;
  uint8_t h[4];
  if (f.read(h, 2) != 2 || h[0] != 0xFF || h[1] != 0xD8) return false;
  // Header segments only: stop at the scan data.
  for (int i = 0; i < 64 && f.read(h, 4) == 4; i++) {
    if (h[0] != 0xFF || h[1] == 0xDA || h[1] == 0xD9) return false;
    const size_t len = h[2] << 8 | h[3];
    if (len < 2) return false;
    if (h[1] == MARK_APP10 && len - 2 >= SIG_LEN && len - 2 <= MAX_PAYLOAD) {
      uint8_t buf[MAX_PAYLOAD];
      if (f.read(buf, len - 2) != len - 2) return false;
      if (isOurs(buf, len - 2)) return parse(buf, len - 2, fx);
      continue;
    }
    if (!f.seek(f.position() + len - 2)) return false;
  }
  return false;
}

bool wallFxRewrite(const char* path, const WallFx& fx) {
  File in = wallFs().open(path, "r");
  if (!in) return false;
  const size_t n = in.size();
  uint8_t* src = (uint8_t*)heap_caps_malloc(n ? n : 1, MALLOC_CAP_SPIRAM);
  const bool read = src && in.read(src, n) == n;
  in.close();
  if (!read || n < 4 || src[0] != 0xFF || src[1] != 0xD8) {
    free(src);
    return false;
  }
  const String tmp = String(path) + ".fx";
  File out = wallFs().open(tmp, "w");
  bool ok = out && out.write(src, 2) == 2;
  const String js = payload(fx);
  if (ok && (fx.layers || fx.glow[0])) {
    const size_t len = 2 + SIG_LEN + js.length();
    const uint8_t head[4] = {0xFF, MARK_APP10, (uint8_t)(len >> 8), (uint8_t)len};
    ok = out.write(head, 4) == 4 && out.write((const uint8_t*)SIG, SIG_LEN) == SIG_LEN &&
         out.write((const uint8_t*)js.c_str(), js.length()) == js.length();
  }
  // The rest as it was, minus an older segment of ours.
  size_t at = 2;
  while (ok && at + 4 <= n && src[at] == 0xFF && src[at + 1] != 0xDA && src[at + 1] != 0xD9) {
    const size_t len = src[at + 2] << 8 | src[at + 3];
    if (len < 2 || at + 2 + len > n) break;
    if (!(src[at + 1] == MARK_APP10 && isOurs(src + at + 4, len - 2)))
      ok = out.write(src + at, 2 + len) == 2 + len;
    at += 2 + len;
  }
  if (ok) ok = out.write(src + at, n - at) == n - at;
  const size_t want = ok ? out.position() : 0;
  free(src);
  if (out) out.close();
  // close() reports nothing: read the size back before the picture is replaced.
  if (ok) {
    File chk = wallFs().open(tmp, "r");
    ok = chk && chk.size() == want;
  }
  if (!ok) {
    wallFs().remove(tmp);
    return false;
  }
  // FAT cannot rename over a file: the old one steps aside first and comes back on failure.
  const String old = String(path) + ".old";
  wallFs().remove(old);
  if (!wallFs().rename(path, old)) {
    wallFs().remove(tmp);
    return false;
  }
  if (!wallFs().rename(tmp, path)) {
    wallFs().rename(old, path);
    wallFs().remove(tmp);
    return false;
  }
  wallFs().remove(old);
  return true;
}

}  // namespace deck
