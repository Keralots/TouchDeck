// Tweenicons player. The engine part mirrors lib/engine.js of the Tweenicons repo.
#include "deck_tweenicons.h"
#include "deck_config.h"
#include "psram_json.h"
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include <esp_task_wdt.h>
#include <math.h>
#include <miniz.h>  // inflate in the ROM
#include <algorithm>
#include <new>
#include <vector>

namespace deck {
namespace {

// std containers in PSRAM: an icon is dozens of small objects.
template <class T>
struct Ps {
  using value_type = T;
  Ps() = default;
  template <class U>
  Ps(const Ps<U>&) {}
  T* allocate(size_t n) {
    void* p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_SPIRAM);
    if (!p) throw std::bad_alloc();
    return (T*)p;
  }
  void deallocate(T* p, size_t) { heap_caps_free(p); }
  template <class U>
  bool operator==(const Ps<U>&) const { return true; }
  template <class U>
  bool operator!=(const Ps<U>&) const { return false; }
};
template <class T>
using Vec = std::vector<T, Ps<T>>;

enum { CX, CY, CSX, CSY, CR, CH, CK, CA, CC, CN };
const char* const CHANNELS[CN] = {"x", "y", "sx", "sy", "r", "h", "k", "a", "c"};
const float DEFAULTS[CN] = {0, 0, 1, 1, 0, 0, 0, 1, 0};
constexpr int MAX_PARTS = 16;
constexpr int MAX_LEVELS = 4;
constexpr int MAX_LEVEL_PX = 512;
constexpr size_t MAX_PRESET_KEYS = 30;
constexpr int MAX_TRACKS = 64;  // per transition or loop
constexpr size_t MAX_HEAD_BYTES = 256 * 1024;
constexpr size_t MAX_ICON_BYTES = 64 * 1024;  // unpacked
// Value range of each channel, as schema/motion.schema.json.
const float CH_MIN[CN] = {-24, -24, -4, -4, -720, -60, -60, 0, 0};
const float CH_MAX[CN] = {24, 24, 4, 4, 720, 60, 60, 1, 1};

struct Pose {
  float v[CN];
};

void mix(const Pose& a, const Pose& b, float t, Pose& out) {
  for (int i = 0; i < CN; i++) out.v[i] = a.v[i] + (b.v[i] - a.v[i]) * t;
}

struct PresetKey {
  float time, progress;
  uint16_t setMask;
  float set[CN];
  float yOffset, rOffset;
};
enum PresetKind : uint8_t { PK_PLAIN, PK_SPIN, PK_SPIN_DOWN, PK_COAST };
struct Preset {
  String name;
  PresetKind kind;
  Vec<PresetKey> keys;
};

enum ColKind : uint8_t { COL_OFF, COL_ACCENT, COL_ERASE, COL_RGB };
struct Col {
  ColKind kind;
  uint32_t rgb;
};

struct Mask {
  const uint8_t* data;
  int16_t x, y, w, h;
};

struct Part {
  float pivot[2];
  Pose rest[2];  // per state, [0] = first (rest) state
  int8_t parent;
  Col from, to;
  bool clip, wipe;
  float rect[4];
  float symmetry;
  Mask masks[MAX_LEVELS];  // data null = a size not kept
};

enum Ease : uint8_t { E_FLOW, E_LINEAR, E_SMOOTH, E_IN, E_OUT };
struct Step {
  uint8_t parts[MAX_PARTS];
  uint8_t count;
  uint16_t preset;
  uint16_t at, ms, stagger;
  Ease ease;
};

struct Key {
  float time;
  Pose pose;
};
struct Track {
  uint8_t part;
  int32_t start, ms;
  Ease ease;
  Vec<Key> keys;
};
struct Seq {
  Vec<Track> tracks;
  int32_t duration = 0;
};

struct Icon {
  uint8_t* block = nullptr;  // the mask bytes the parts point into
  int levels = 0;            // mask sizes kept, smallest first
  int players = 0;
  String id;
  TweenHa ha;
  Vec<Part> parts;
  Vec<Step> to[2];  // steps played when entering state 0 / state 1
  Vec<Step> loop;   // while in state 1
  Seq cycle;        // the loop's tracks, shared by the players
};

}  // namespace

struct TweenPack {
  size_t size = 0;    // of the file
  size_t blocks = 0;  // where the icons start in it
  uint32_t version = 0;
  int levels[MAX_LEVELS] = {};
  int levelCount = 0;
  Vec<Preset> presets;
  JsonDocument index{psramJson()};  // id -> {title, at, size, raw}
  Vec<Icon*> icons;                 // unpacked ones
};

namespace {

TweenPack* s_pack = nullptr;

// --- Engine (lib/engine.js) ---------------------------------------------------------
float smooth(float t) { return t * t * (3 - 2 * t); }

float curve(Ease e, float t) {
  switch (e) {
    case E_LINEAR: return t;
    case E_IN: return t * t;
    case E_OUT: return 1 - (1 - t) * (1 - t);
    default: return smooth(t);
  }
}

// A monotone cubic passes through a moving key without braking at every
// waypoint. Only a change in direction brings that channel to rest.
void flow(const Vec<Key>& keys, size_t j, float u, Pose& out) {
  const Key& ka = keys[j - 1];
  const Key& kb = keys[j];
  const float span = kb.time - ka.time;
  mix(ka.pose, kb.pose, smooth(u), out);
  auto slope = [&](size_t i, int c) -> float {
    if (i == 0 || i == keys.size() - 1) return 0;
    const float v1 = (keys[i].pose.v[c] - keys[i - 1].pose.v[c]) / (keys[i].time - keys[i - 1].time);
    const float v2 = (keys[i + 1].pose.v[c] - keys[i].pose.v[c]) / (keys[i + 1].time - keys[i].time);
    return v1 * v2 > 0 ? 2 * v1 * v2 / (v1 + v2) : 0;
  };
  for (int c = 0; c < CN; c++)
    if (ka.pose.v[c] != kb.pose.v[c])
      out.v[c] += span * u * (1 - u) * ((1 - u) * slope(j - 1, c) - u * slope(j, c));
}

void frames(const Preset& pr, const Pose& from, Pose to, float symmetry, Vec<Key>& keys) {
  if (pr.kind == PK_SPIN) {
    to = from;
    to.v[CR] = from.v[CR] + 360;
  } else if (pr.kind == PK_SPIN_DOWN) {
    to.v[CR] = symmetry * roundf((from.v[CR] + 305) / symmetry);
  } else if (pr.kind == PK_COAST) {  // on to the next symmetric position, at least 20 degrees ahead
    to.v[CR] = symmetry * ceilf((from.v[CR] + 20) / symmetry);
  }
  keys.clear();
  keys.push_back({0, from});
  for (const PresetKey& k : pr.keys) {
    Key key;
    key.time = k.time;
    mix(from, to, k.progress, key.pose);
    for (int c = 0; c < CN; c++)
      if (k.setMask & (1 << c)) key.pose.v[c] = k.set[c];
    key.pose.v[CY] += k.yOffset;
    key.pose.v[CR] += k.rOffset;
    keys.push_back(key);
  }
  keys.push_back({1, to});
}

// target: the state being entered. loop: start every part from its rest pose there.
void sequence(const Vec<Preset>& presets, const Icon& ic, const Vec<Step>& steps, int target, bool loop,
              const Pose* current, Seq& seq) {
  seq.tracks.clear();
  seq.duration = 0;
  for (const Step& s : steps) {
    for (uint8_t n = 0; n < s.count; n++) {
      const uint8_t pi = s.parts[n];
      const Part& p = ic.parts[pi];
      Track t;
      t.part = pi;
      t.start = s.at + n * s.stagger;
      t.ms = s.ms;
      t.ease = s.ease;
      frames(presets[s.preset], loop ? p.rest[1] : current[pi], p.rest[target], p.symmetry, t.keys);
      seq.duration = std::max(seq.duration, t.start + t.ms);
      seq.tracks.push_back(std::move(t));
    }
  }
}

// Whole milliseconds, reduced per track before the float: a loop runs for weeks.
void sample(const Seq& seq, int64_t elapsed, bool loop, Pose* poses) {
  for (const Track& tr : seq.tracks) {
    int64_t at = elapsed - tr.start;
    if (loop && at > 0) at %= tr.ms;
    const float t = at <= 0 ? 0 : at >= tr.ms ? 1 : (float)at / tr.ms;
    if (t <= 0) { poses[tr.part] = tr.keys.front().pose; continue; }
    if (t >= 1) { poses[tr.part] = tr.keys.back().pose; continue; }
    size_t j = 1;
    while (j < tr.keys.size() - 1 && tr.keys[j].time < t) j++;
    const float a = tr.keys[j - 1].time, b = tr.keys[j].time;
    const float u = b > a ? (t - a) / (b - a) : 1;
    if (tr.ease == E_FLOW) flow(tr.keys, j, u, poses[tr.part]);
    else mix(tr.keys[j - 1].pose, tr.keys[j].pose, curve(tr.ease, u), poses[tr.part]);
  }
}

// --- Pack parsing --------------------------------------------------------------------
int presetIndex(const Vec<Preset>& presets, const char* name) {
  for (size_t i = 0; i < presets.size(); i++)
    if (presets[i].name == name) return (int)i;
  return -1;
}

// A missing value takes dflt; false for a non-number or one outside lo..hi (also NaN, infinity).
bool num(JsonVariantConst v, float lo, float hi, float dflt, float& out) {
  if (v.isNull()) { out = dflt; return true; }
  if (!v.is<float>()) return false;
  out = v.as<float>();
  return out >= lo && out <= hi;
}

bool whole(JsonVariantConst v, int lo, int hi, int& out) {
  if (!v.is<int>()) return false;
  out = v.as<int>();
  return out >= lo && out <= hi;
}

bool parseCol(const char* s, ColKind dflt, Col& out) {
  out = {dflt, 0};
  if (!s || !*s) return true;
  if (!strcmp(s, "off")) out.kind = COL_OFF;
  else if (!strcmp(s, "accent")) out.kind = COL_ACCENT;
  else if (!strcmp(s, "ink") || !strcmp(s, "surface")) out.kind = COL_ERASE;  // cut-outs: real holes here
  else if (!strcmp(s, "white")) out = {COL_RGB, 0xFFFFFF};
  else if (s[0] == '#' && strlen(s) == 7 && strspn(s + 1, "0123456789abcdefABCDEF") == 6)
    out = {COL_RGB, (uint32_t)strtoul(s + 1, nullptr, 16)};
  else return false;
  return true;
}

bool parsePose(JsonObjectConst o, Pose& p) {
  for (int c = 0; c < CN; c++)
    if (!num(o[CHANNELS[c]], CH_MIN[c], CH_MAX[c], DEFAULTS[c], p.v[c])) return false;
  return true;
}

// loop: the 1200 ms transition limit does not apply.
bool parseSteps(JsonArrayConst arr, const JsonArrayConst names, const Vec<Preset>& presets, bool loop,
                Vec<Step>& out, String& err) {
  int tracks = 0;
  for (JsonObjectConst s : arr) {
    Step st = {};
    const int pr = presetIndex(presets, s["preset"] | "");
    if (pr < 0) { err = String("unknown preset ") + (const char*)(s["preset"] | ""); return false; }
    st.preset = (uint16_t)pr;
    int at, ms, stagger = 0;
    if (!whole(s["at"], 0, 1200, at) || !whole(s["ms"], 50, 6000, ms) ||
        (!s["stagger"].isNull() && !whole(s["stagger"], 0, 1000, stagger))) {
      err = "bad step timing";
      return false;
    }
    st.at = (uint16_t)at;
    st.ms = (uint16_t)ms;
    st.stagger = (uint16_t)stagger;
    const char* e = s["ease"] | "flow";
    st.ease = !strcmp(e, "linear") ? E_LINEAR : !strcmp(e, "smooth") ? E_SMOOTH : !strcmp(e, "in") ? E_IN
            : !strcmp(e, "out") ? E_OUT : E_FLOW;
    for (const char* n : s["parts"].as<JsonArrayConst>()) {
      int found = -1;
      for (size_t i = 0; i < names.size(); i++)
        if (!strcmp(names[i]["name"] | "", n ? n : "")) found = (int)i;
      if (found < 0 || st.count >= MAX_PARTS) { err = String("unknown part ") + (n ? n : ""); return false; }
      st.parts[st.count++] = (uint8_t)found;
    }
    tracks += st.count;
    if (!st.count || tracks > MAX_TRACKS) { err = "bad step parts"; return false; }
    if (!loop && at + stagger * (st.count - 1) + ms > 1200) { err = "transition too long"; return false; }
    out.push_back(st);
  }
  if (out.empty()) err = "no steps";
  return !out.empty();
}

bool parsePreset(const char* name, JsonArrayConst keys, Preset& pr) {
  pr.name = name;
  pr.kind = pr.name == "spin" ? PK_SPIN : pr.name == "spin-down" ? PK_SPIN_DOWN
          : pr.name == "coast" ? PK_COAST : PK_PLAIN;
  if (keys.size() > MAX_PRESET_KEYS) return false;
  float last = 0;  // times rise strictly between the implied 0 and 1
  for (JsonArrayConst k : keys) {
    PresetKey key = {};
    JsonObjectConst o = k[2];
    if (!num(k[0], last + 0.001f, 0.999f, -1, key.time) || key.time < 0 || !num(k[1], -4, 4, 0, key.progress) ||
        !num(o["yOffset"], -24, 24, 0, key.yOffset) || !num(o["rOffset"], -720, 720, 0, key.rOffset))
      return false;
    for (int c = 0; c < CN; c++) {
      if (o[CHANNELS[c]].isNull()) continue;
      if (!num(o[CHANNELS[c]], CH_MIN[c], CH_MAX[c], 0, key.set[c])) return false;
      key.setMask |= 1 << c;
    }
    last = key.time;
    pr.keys.push_back(key);
  }
  return true;
}

bool parseRect(JsonVariantConst v, float* rect) {
  if (v.size() != 4) return false;
  for (int i = 0; i < 4; i++)
    if (v[i].isNull() || !num(v[i], i < 2 ? -48 : 0, 96, 0, rect[i])) return false;
  return true;
}

// masks / maskBytes: the pack's mask area. e: [offset, x, y, w, h].
bool parseMask(JsonArrayConst e, int level, const uint8_t* masks, size_t maskBytes, Mask& out) {
  const int lim = level * 4;  // the art may stick out of its 24 units, not by this much
  int x, y, w, h;
  if (!e[0].is<uint32_t>() || !whole(e[1], -lim, lim, x) || !whole(e[2], -lim, lim, y) || !whole(e[3], 0, lim, w) ||
      !whole(e[4], 0, lim, h))
    return false;
  if (!w || !h) {
    out = {masks, 0, 0, 0, 0};
    return true;
  }
  const uint32_t off = e[0].as<uint32_t>();
  if ((uint64_t)off + (uint64_t)w * h > maskBytes) return false;
  out = {masks + off, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h};
  return true;
}

bool parsePart(JsonObjectConst d, const Icon& ic, JsonArrayConst parts, Part& p, String& err) {
  const char* s0 = ic.ha.rest.c_str();
  const char* s1 = ic.ha.active.c_str();
  if (!num(d["pivot"][0], -12, 36, 12, p.pivot[0]) || !num(d["pivot"][1], -12, 36, 12, p.pivot[1])) {
    err = "bad pivot";
    return false;
  }
  if (!parsePose(d["pose"][s0], p.rest[0]) || !parsePose(d["pose"][s1], p.rest[1])) { err = "bad pose"; return false; }
  p.parent = -1;
  if (const char* par = d["parent"]) {
    for (size_t i = 0; i < ic.parts.size(); i++)
      if (!strcmp(parts[i]["name"] | "", par)) p.parent = (int8_t)i;
    if (p.parent < 0) { err = "parent must come first"; return false; }
  }
  if (!parseCol(d["fill"]["from"], COL_OFF, p.from) || !parseCol(d["fill"]["to"], COL_ACCENT, p.to)) {
    err = "bad colour";
    return false;
  }
  p.wipe = !d["wipe"].isNull();
  p.clip = !p.wipe && !d["clip"].isNull();
  if ((p.wipe && !parseRect(d["wipe"], p.rect)) || (p.clip && !parseRect(d["clip"], p.rect))) {
    err = "bad clip";
    return false;
  }
  if (!num(d["symmetry"], 1, 360, 360, p.symmetry)) { err = "bad symmetry"; return false; }
  return true;
}

bool parseIcon(const char* id, JsonObjectConst src, const TweenPack& pk, const uint8_t* masks, size_t maskBytes,
               Icon& ic, String& err) {
  JsonObjectConst m = src["motion"];
  JsonArrayConst parts = src["parts"];
  JsonArrayConst states = m["states"];
  ic.id = id;
  ic.ha.domain = m["ha"]["domain"] | "";
  ic.ha.stateFrom = m["ha"]["state_from"] | "";
  ic.ha.rest = states[0] | "";
  ic.ha.active = states[1] | "";
  if (!ic.id.length() || states.size() != 2 || !ic.ha.rest.length() || !ic.ha.active.length() ||
      ic.ha.rest == ic.ha.active) {
    err = "bad states";
    return false;
  }
  if (!parts.size() || parts.size() > MAX_PARTS) { err = "bad part count"; return false; }
  for (JsonObjectConst pj : parts) {
    Part p = {};
    if (!parsePart(m["parts"][pj["name"] | ""], ic, parts, p, err)) return false;
    JsonArrayConst ms = pj["masks"];
    if ((int)ms.size() != pk.levelCount) { err = "mask count"; return false; }
    for (int l = 0; l < pk.levelCount; l++)
      if (!parseMask(ms[l], pk.levels[l], masks, maskBytes, p.masks[l])) { err = "bad mask"; return false; }
    ic.parts.push_back(p);
  }
  JsonVariantConst loop = m["loop"][ic.ha.active];
  if (!parseSteps(m["transitions"][ic.ha.rest], parts, pk.presets, false, ic.to[0], err) ||
      !parseSteps(m["transitions"][ic.ha.active], parts, pk.presets, false, ic.to[1], err) ||
      (!loop.isNull() && !parseSteps(loop, parts, pk.presets, true, ic.loop, err)))
    return false;
  if (!ic.loop.empty()) sequence(pk.presets, ic, ic.loop, 1, true, nullptr, ic.cycle);
  return true;
}

// A whole number of file bytes into PSRAM; null and err when that fails.
uint8_t* readBytes(File& f, size_t at, size_t len, String& err) {
  uint8_t* mem = (uint8_t*)heap_caps_malloc(len, MALLOC_CAP_SPIRAM);
  if (!mem) err = "no memory for the pack";
  else if (!f.seek(at) || f.read(mem, len) != len) err = "pack read failed";
  else return mem;
  heap_caps_free(mem);
  return nullptr;
}

// pk.size is set; fills the rest.
bool parseHead(File& f, TweenPack& pk, String& err) {
  uint8_t start[8];
  if (pk.size < sizeof(start) || f.read(start, sizeof(start)) != sizeof(start) || memcmp(start, "TWPK", 4)) {
    err = pk.size >= 4 && !memcmp(start, "SCPK", 4) ? "old pack format, build it again" : "not a Tweenicons pack";
    return false;
  }
  uint32_t headLen;
  memcpy(&headLen, start + 4, 4);
  if (!headLen || headLen > MAX_HEAD_BYTES || headLen > pk.size - sizeof(start)) { err = "bad pack header"; return false; }
  pk.blocks = sizeof(start) + headLen;
  uint8_t* text = readBytes(f, sizeof(start), headLen, err);
  if (!text) return false;
  JsonDocument doc(psramJson());
  const DeserializationError je = deserializeJson(doc, (const char*)text, headLen);
  heap_caps_free(text);
  if (je == DeserializationError::NoMemory) throw std::bad_alloc();
  if (je) { err = "pack header is not JSON"; return false; }
  if ((doc["format"] | 0) != 2) { err = "unsupported pack format"; return false; }

  JsonArrayConst levels = doc["levels"];
  if (!levels.size() || levels.size() > MAX_LEVELS) { err = "bad mask sizes"; return false; }
  for (JsonVariantConst v : levels) {  // smallest first
    int l;
    if (!whole(v, pk.levelCount ? pk.levels[pk.levelCount - 1] + 1 : 8, MAX_LEVEL_PX, l)) {
      err = "bad mask sizes";
      return false;
    }
    pk.levels[pk.levelCount++] = l;
  }
  for (JsonPairConst kv : doc["presets"].as<JsonObjectConst>()) {
    Preset pr;
    if (!parsePreset(kv.key().c_str(), kv.value(), pr)) { err = String("bad preset ") + kv.key().c_str(); return false; }
    pk.presets.push_back(std::move(pr));
  }
  const size_t room = pk.size - pk.blocks;
  for (JsonPairConst kv : doc["icons"].as<JsonObjectConst>()) {
    int at, size, raw;
    if (!whole(kv.value()["at"], 0, (int)room, at) || !whole(kv.value()["size"], 1, (int)(room - at), size) ||
        !whole(kv.value()["raw"], 5, (int)MAX_ICON_BYTES, raw)) {
      err = String(kv.key().c_str()) + ": bad place in the pack";
      return false;
    }
  }
  if (!doc["icons"].as<JsonObjectConst>().size()) { err = "pack has no icons"; return false; }
  pk.index.set(doc["icons"]);
  if (pk.index.overflowed()) throw std::bad_alloc();
  return true;
}

void dropIcon(Icon* ic) {
  if (!ic) return;
  heap_caps_free(ic->block);
  ic->~Icon();
  heap_caps_free(ic);
}

// The icon's block, unpacked; null and err when it is damaged.
uint8_t* unpack(File& f, size_t at, size_t size, size_t raw, String& err) {
  uint8_t* packed = readBytes(f, at, size, err);
  if (!packed) return nullptr;
  uint8_t* out = (uint8_t*)heap_caps_malloc(raw, MALLOC_CAP_SPIRAM);
  tinfl_decompressor* z = (tinfl_decompressor*)heap_caps_malloc(sizeof(tinfl_decompressor), MALLOC_CAP_SPIRAM);
  bool ok = false;
  if (!out || !z) err = "no memory for the icon";
  else {
    tinfl_init(z);
    size_t in = size, got = raw;
    ok = tinfl_decompress(z, packed, &in, out, out, &got, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) == TINFL_STATUS_DONE &&
         got == raw;
    if (!ok) err = "damaged icon";
  }
  heap_caps_free(z);
  heap_caps_free(packed);
  if (ok) return out;
  heap_caps_free(out);
  return nullptr;
}

// Mask sizes for an icon of px pixels. Its largest part counts, and MASK_GROW on the way there.
constexpr float MASK_FIT = 0.95f, MASK_GROW = 1.3f;
float poseGrow(const Pose& q) {
  const float rad = (float)M_PI / 180;
  return fmaxf(fabsf(q.v[CSX]), fabsf(q.v[CSY])) / (cosf(q.v[CH] * rad) * cosf(q.v[CK] * rad));  // skews: 60 degrees at most
}
int levelsFor(const TweenPack& pk, const Icon& ic, int px) {
  float grow = 1;
  for (const Part& p : ic.parts)
    for (int s = 0; s < 2; s++)
      grow = fmaxf(grow, poseGrow(p.rest[s]) * (p.parent >= 0 ? poseGrow(ic.parts[p.parent].rest[s]) : 1));
  int li = 0;
  while (li < pk.levelCount - 1 && pk.levels[li] < px * grow * MASK_GROW * MASK_FIT) li++;
  return li + 1;
}

// Swaps the unpacked block (raw bytes) for the masks of the first sizes only: the largest is
// 3/4 of it. Masks that share bytes would grow by the copy: those keep the block.
bool keepLevels(Icon& ic, int levels, size_t raw) {
  size_t n = 1;
  for (const Part& p : ic.parts)
    for (int l = 0; l < levels; l++) n += (size_t)p.masks[l].w * p.masks[l].h;
  if (n >= raw) {
    ic.levels = MAX_LEVELS;
    return true;
  }
  uint8_t* kept = (uint8_t*)heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
  if (!kept) return false;
  uint8_t* to = kept;
  for (Part& p : ic.parts)
    for (int l = 0; l < MAX_LEVELS; l++) {
      Mask& m = p.masks[l];
      if (l >= levels) { m = {}; continue; }
      const size_t size = (size_t)m.w * m.h;
      memcpy(to, m.data, size);
      m.data = to;
      to += size;
    }
  heap_caps_free(ic.block);
  ic.block = kept;
  ic.levels = levels;
  return true;
}

// One icon of the pack out of its file, for dropIcon(); null and err when it is bad.
// Keeps the mask sizes it needs at px pixels.
Icon* loadIcon(File& f, const TweenPack& pk, const char* id, int px, String& err) {
  JsonObjectConst e = pk.index[id];
  const size_t raw = e["raw"] | 0;
  uint8_t* block = raw ? unpack(f, pk.blocks + (e["at"] | 0u), e["size"] | 0u, raw, err) : nullptr;
  if (!block) return nullptr;
  void* mem = heap_caps_malloc(sizeof(Icon), MALLOC_CAP_SPIRAM);
  if (!mem) {
    heap_caps_free(block);
    err = "no memory for the icon";
    return nullptr;
  }
  Icon* ic = new (mem) Icon();
  ic->block = block;
  bool ok = false;
  uint32_t len;
  memcpy(&len, block, 4);
  if (len > raw - 4) err = "damaged icon";
  else {
    try {
      JsonDocument doc(psramJson());
      const DeserializationError je = deserializeJson(doc, (const char*)block + 4, len);
      if (je == DeserializationError::NoMemory) throw std::bad_alloc();
      if (je) err = "icon is not JSON";
      else ok = parseIcon(id, doc.as<JsonObjectConst>(), pk, block + 4 + len, raw - 4 - len, *ic, err);
    } catch (const std::bad_alloc&) {
      err = "no memory for the icon";
    }
  }
  if (ok && !keepLevels(*ic, levelsFor(pk, *ic, px), raw)) {
    err = "no memory for the icon";
    ok = false;
  }
  if (ok) return ic;
  dropIcon(ic);
  return nullptr;
}

File openPack() {
  try {
    return LittleFS.open(tweenPath(), "r");
  } catch (const std::bad_alloc&) {
    return File();
  }
}

// The unpacked icon, from the pack in use when no tile has it yet.
Icon* findIcon(const String& id, int px) {
  for (Icon* ic : s_pack->icons)
    if (ic->id == id) return ic;
  String err;
  File f = openPack();
  Icon* ic = f ? loadIcon(f, *s_pack, id.c_str(), px, err) : nullptr;
  if (!ic) {
    Serial.printf("Deck: animated icon %s: %s\n", id.c_str(), f ? err.c_str() : "no pack file");
    return nullptr;
  }
  try {
    s_pack->icons.push_back(ic);
  } catch (const std::bad_alloc&) {
    dropIcon(ic);
    return nullptr;
  }
  return ic;
}

// --- Compositor ----------------------------------------------------------------------
struct Aff {
  float a, b, c, d, e, f;  // x' = a x + c y + e, y' = b x + d y + f (SVG order)
};
Aff mul(const Aff& m, const Aff& n) {
  return {m.a * n.a + m.c * n.b, m.b * n.a + m.d * n.b, m.a * n.c + m.c * n.d,
          m.b * n.c + m.d * n.d, m.a * n.e + m.c * n.f + m.e, m.b * n.e + m.d * n.f + m.f};
}
Aff translate(float x, float y) { return {1, 0, 0, 1, x, y}; }
Aff scale(float x, float y) { return {x, 0, 0, y, 0, 0}; }
bool invert(const Aff& m, Aff& out) {
  const float det = m.a * m.d - m.b * m.c;
  if (fabsf(det) < 1e-9f) return false;
  const float id = 1 / det;
  out = {m.d * id, -m.b * id, -m.c * id, m.a * id, (m.c * m.f - m.d * m.e) * id, (m.b * m.e - m.a * m.f) * id};
  return true;
}

// translate(pivot + xy) rotate(r) skewX(h) skewY(k) scale(sx sy) translate(-pivot), as engine.js.
Aff partAff(const Part& p, const Pose& q) {
  const float rad = q.v[CR] * (float)M_PI / 180;
  // An overshoot may carry a skew past its range; near 90 degrees it has no size.
  const float h = fminf(80, fmaxf(-80, q.v[CH])), k = fminf(80, fmaxf(-80, q.v[CK]));
  const Aff rot = {cosf(rad), sinf(rad), -sinf(rad), cosf(rad), 0, 0};
  const Aff skx = {1, 0, tanf(h * (float)M_PI / 180), 1, 0, 0};
  const Aff sky = {1, tanf(k * (float)M_PI / 180), 0, 1, 0, 0};
  Aff m = translate(q.v[CX] + p.pivot[0], q.v[CY] + p.pivot[1]);
  m = mul(m, rot);
  m = mul(m, skx);
  m = mul(m, sky);
  m = mul(m, scale(q.v[CSX], q.v[CSY]));
  return mul(m, translate(-p.pivot[0], -p.pivot[1]));
}

inline uint32_t maskAt(const Mask& m, int x, int y) {
  return ((unsigned)x >= (unsigned)m.w || (unsigned)y >= (unsigned)m.h) ? 0 : m.data[y * m.w + x];
}

// Coverage 0..255 at 16.16 mask coordinates already moved by half a pixel.
inline uint32_t bilinear(const Mask& m, int32_t u, int32_t v) {
  const int x = u >> 16, y = v >> 16;
  const uint32_t fx = (u >> 8) & 255, fy = (v >> 8) & 255;
  uint32_t p00, p10, p01, p11;
  if (x >= 0 && y >= 0 && x < m.w - 1 && y < m.h - 1) {
    const uint8_t* r = m.data + y * m.w + x;
    p00 = r[0]; p10 = r[1]; p01 = r[m.w]; p11 = r[m.w + 1];
  } else {
    p00 = maskAt(m, x, y); p10 = maskAt(m, x + 1, y);
    p01 = maskAt(m, x, y + 1); p11 = maskAt(m, x + 1, y + 1);
  }
  const uint32_t top = p00 * (256 - fx) + p10 * fx, bot = p01 * (256 - fx) + p11 * fx;
  return (top * (256 - fy) + bot * fy) >> 16;
}

// Narrows [t0, t1] to the steps t where lo < s + ds * t < hi.
void span(float s, float ds, float lo, float hi, float& t0, float& t1) {
  if (fabsf(ds) < 1e-7f) {
    if (s <= lo || s >= hi) t1 = -1;  // t0 is never below 0
    return;
  }
  float a = (lo - s) / ds, b = (hi - s) / ds;
  if (a > b) std::swap(a, b);
  t0 = fmaxf(t0, a);
  t1 = fminf(t1, b);
}

inline uint8_t mul255(uint32_t a, uint32_t b) { return (uint8_t)((a * b + 127) / 255); }

// One part into a premultiplied B, G, R, A buffer. colAmt / eraseAmt: how much of the
// coverage paints rgb and how much cuts a hole.
void drawPart(const Part& p, const Aff& glyph, const Aff* wipeInv, uint8_t* buf, int px, float alpha,
              float colAmt, float eraseAmt, uint32_t rgb) {
  const float unit = px / 24.0f;
  const float sc = sqrtf(fmaxf(glyph.a * glyph.a + glyph.b * glyph.b, glyph.c * glyph.c + glyph.d * glyph.d));
  int li = 0;
  while (li < s_pack->levelCount - 1 && p.masks[li + 1].data && s_pack->levels[li] < px * sc * MASK_FIT) li++;
  const Mask& mk = p.masks[li];
  if (!mk.w || !mk.h) return;
  const float k = s_pack->levels[li] / 24.0f;
  // mask pixels -> units -> device pixels
  const Aff full = mul(mul(scale(unit, unit), glyph), mul(scale(1 / k, 1 / k), translate(mk.x, mk.y)));
  Aff inv;
  if (!invert(full, inv)) return;
  // The 16.16 steps below must fit: a part squeezed this thin shows nothing.
  constexpr float STEP_MAX = 8192;
  if (!(fabsf(inv.a) < STEP_MAX && fabsf(inv.b) < STEP_MAX && fabsf(inv.c) < STEP_MAX && fabsf(inv.d) < STEP_MAX)) return;
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  const float cx[4] = {0, (float)mk.w, 0, (float)mk.w}, cy[4] = {0, 0, (float)mk.h, (float)mk.h};
  for (int i = 0; i < 4; i++) {
    const float X = full.a * cx[i] + full.c * cy[i] + full.e, Y = full.b * cx[i] + full.d * cy[i] + full.f;
    x0 = fminf(x0, X); x1 = fmaxf(x1, X); y0 = fminf(y0, Y); y1 = fmaxf(y1, Y);
  }
  const float edge = (float)px;
  int ix0 = (int)floorf(fminf(edge, fmaxf(0, x0))), iy0 = (int)floorf(fminf(edge, fmaxf(0, y0)));
  int ix1 = (int)ceilf(fminf(edge, fmaxf(0, x1))) - 1, iy1 = (int)ceilf(fminf(edge, fmaxf(0, y1))) - 1;
  if (p.clip) {  // a device rectangle: the pixels whose centre is inside, as a wipe
    const auto first = [&](float u) { return (int)ceilf(fminf(edge, fmaxf(0, u * unit)) - 0.5f); };
    ix0 = std::max(ix0, first(p.rect[0])); iy0 = std::max(iy0, first(p.rect[1]));
    ix1 = std::min(ix1, first(p.rect[0] + p.rect[2]) - 1); iy1 = std::min(iy1, first(p.rect[1] + p.rect[3]) - 1);
  }
  if (ix0 > ix1 || iy0 > iy1) return;
  const uint32_t a8 = (uint32_t)(alpha * 256 + 0.5f);
  const uint32_t col8 = (uint32_t)(colAmt * 255 + 0.5f), erase8 = (uint32_t)(eraseAmt * 255 + 0.5f);
  const uint32_t sr = rgb >> 16 & 255, sg = rgb >> 8 & 255, sb = rgb & 255;
  const int32_t du = (int32_t)(inv.a * 65536), dv = (int32_t)(inv.b * 65536);
  for (int y = iy0; y <= iy1; y++) {
    // Mask coordinates at this row's first pixel centre, less half a pixel for the bilinear grid.
    const float fy = y + 0.5f, fx = ix0 + 0.5f;
    const float u = inv.a * fx + inv.c * fy + inv.e - 0.5f, v = inv.b * fx + inv.d * fy + inv.f - 0.5f;
    float t0 = 0, t1 = (float)(ix1 - ix0);
    span(u, inv.a, -1, (float)mk.w, t0, t1);
    span(v, inv.b, -1, (float)mk.h, t0, t1);
    if (t0 > t1) continue;
    const int s0 = (int)ceilf(t0), s1 = (int)floorf(t1);
    int32_t ui = (int32_t)((u + inv.a * s0) * 65536), vi = (int32_t)((v + inv.b * s0) * 65536);
    uint8_t* o = buf + (y * px + ix0 + s0) * 4;  // B, G, R, A, premultiplied
    for (int s = s0; s <= s1; s++, ui += du, vi += dv, o += 4) {
      if (wipeInv) {
        const float ux = (ix0 + s + 0.5f) / unit, uy = fy / unit;
        const float wx = wipeInv->a * ux + wipeInv->c * uy + wipeInv->e;
        const float wy = wipeInv->b * ux + wipeInv->d * uy + wipeInv->f;
        if (wx < p.rect[0] || wy < p.rect[1] || wx > p.rect[0] + p.rect[2] || wy > p.rect[1] + p.rect[3]) continue;
      }
      const uint32_t cov = (bilinear(mk, ui, vi) * a8) >> 8;
      if (!cov) continue;
      if (erase8) {
        const uint32_t keep = 255 - mul255(erase8, cov);
        o[0] = mul255(o[0], keep); o[1] = mul255(o[1], keep);
        o[2] = mul255(o[2], keep); o[3] = mul255(o[3], keep);
      }
      if (col8) {
        const uint32_t sa = mul255(col8, cov), keep = 255 - sa;
        o[0] = (uint8_t)(mul255(sb, sa) + mul255(o[0], keep));
        o[1] = (uint8_t)(mul255(sg, sa) + mul255(o[1], keep));
        o[2] = (uint8_t)(mul255(sr, sa) + mul255(o[2], keep));
        o[3] = (uint8_t)(sa + mul255(o[3], keep));
      }
    }
  }
}

uint32_t blend(uint32_t a, uint32_t b, float t) {
  uint32_t out = 0;
  for (int s = 0; s < 24; s += 8) {
    const float x = (a >> s & 255), y = (b >> s & 255);
    out |= (uint32_t)(x + (y - x) * t + 0.5f) << s;
  }
  return out;
}

}  // namespace

struct TweenPlayer {
  Icon* ic;
  int active;
  Pose pose[MAX_PARTS];
  bool playing;
  Seq play;
  int32_t time;
  int direction;
  int64_t clock;
};

const char* tweenPath() { return "/tweenicons.pack"; }

void tweenDrop(TweenPack* pack) {
  if (!pack) return;
  for (Icon* ic : pack->icons) dropIcon(ic);
  pack->~TweenPack();
  heap_caps_free(pack);
}

// FNV-1a over the whole file.
static bool hashFile(File& f, uint32_t& hash, String& err) {
  constexpr size_t CHUNK = 16 * 1024;
  uint8_t* buf = (uint8_t*)heap_caps_malloc(CHUNK, MALLOC_CAP_SPIRAM);
  if (!buf) { err = "no memory for the pack"; return false; }
  hash = 2166136261u;
  size_t done = 0, n;
  f.seek(0);
  while ((n = f.read(buf, CHUNK)) > 0) {
    for (size_t i = 0; i < n; i++) hash = (hash ^ buf[i]) * 16777619u;
    done += n;
  }
  heap_caps_free(buf);
  if (done != f.size()) err = "pack read failed";
  return done == f.size();
}

TweenPack* tweenRead(const char* path, bool everyIcon, String& err) {
  if (!deckFsReady() || !LittleFS.exists(path)) { err = "no Tweenicons pack on the device"; return nullptr; }
  File f = LittleFS.open(path, "r");
  const size_t size = f ? f.size() : 0;
  if (!size || size > TWEEN_MAX_BYTES) { err = "pack missing or too large"; return nullptr; }
  void* mem = heap_caps_malloc(sizeof(TweenPack), MALLOC_CAP_SPIRAM);
  if (!mem) { err = "no memory for the pack"; return nullptr; }
  TweenPack* pk = new (mem) TweenPack();
  pk->size = size;
  bool ok = false;
  try {
    ok = parseHead(f, *pk, err) && hashFile(f, pk->version, err);
  } catch (const std::bad_alloc&) {
    err = "no memory for the pack";
  }
  for (JsonPairConst kv : pk->index.as<JsonObjectConst>()) {
    if (!ok || !everyIcon) break;
    Icon* ic = loadIcon(f, *pk, kv.key().c_str(), 1, err);
    if (!ic) {
      ok = false;
      err = String(kv.key().c_str()) + ": " + err;
    }
    dropIcon(ic);
    if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();  // hundreds of icons take seconds
  }
  if (ok) return pk;
  tweenDrop(pk);
  return nullptr;
}

void tweenUse(TweenPack* pack) {
  tweenDrop(s_pack);
  s_pack = pack;
  if (pack) Serial.printf("Deck: Tweenicons pack %u bytes, %u icons\n", (unsigned)pack->size, (unsigned)tweenCount());
}

void tweenTrim() {
  if (!s_pack) return;
  Vec<Icon*>& all = s_pack->icons;
  all.erase(std::remove_if(all.begin(), all.end(), [](Icon* ic) {
    if (ic->players) return false;
    dropIcon(ic);
    return true;
  }), all.end());
}

size_t tweenCount() { return s_pack ? s_pack->index.size() : 0; }
size_t tweenLoaded() { return s_pack ? s_pack->icons.size() : 0; }
uint32_t tweenVersion() { return s_pack ? s_pack->version : 0; }
size_t tweenFileSize() { return s_pack ? s_pack->size : 0; }
bool tweenHas(const String& id) { return s_pack && !s_pack->index[id].isNull(); }

TweenPlayer* tweenCreate(const String& id, bool active, int px) {
  Icon* ic = tweenHas(id) ? findIcon(id, px) : nullptr;
  if (!ic) return nullptr;
  void* mem = heap_caps_malloc(sizeof(TweenPlayer), MALLOC_CAP_SPIRAM);
  if (!mem) return nullptr;
  TweenPlayer* p = new (mem) TweenPlayer();
  p->ic = ic;
  ic->players++;
  p->active = active ? 1 : 0;
  for (size_t i = 0; i < ic->parts.size(); i++) p->pose[i] = ic->parts[i].rest[p->active];
  return p;
}

void tweenFree(TweenPlayer* p) {
  if (!p) return;
  p->ic->players--;
  p->~TweenPlayer();
  heap_caps_free(p);
}

void tweenFit(TweenPlayer* p, int px) {
  Icon& ic = *p->ic;
  if (levelsFor(*s_pack, ic, px) <= ic.levels) return;
  String err;
  File f = openPack();
  Icon* more = f ? loadIcon(f, *s_pack, ic.id.c_str(), px, err) : nullptr;
  if (!more) return;  // drawn from the largest masks there are
  std::swap(ic.block, more->block);
  std::swap(ic.levels, more->levels);
  for (size_t i = 0; i < ic.parts.size(); i++) memcpy(ic.parts[i].masks, more->parts[i].masks, sizeof(Part::masks));
  dropIcon(more);
}

const TweenHa& tweenHa(const TweenPlayer* p) { return p->ic->ha; }

static void rest(TweenPlayer* p) {
  p->playing = false;
  p->play.tracks = {};
  p->clock = 0;
  for (size_t i = 0; i < p->ic->parts.size(); i++) p->pose[i] = p->ic->parts[i].rest[p->active];
}

void tweenSettle(TweenPlayer* p) {
  if (p) rest(p);
}

void tweenSetActive(TweenPlayer* p, bool active, bool animate) {
  if (!p || p->active == (active ? 1 : 0)) return;
  p->active = active ? 1 : 0;
  if (!animate) { rest(p); return; }
  // A second change during travel retraces the path from this frame.
  if (p->playing) { p->direction = -p->direction; return; }
  try {
    sequence(s_pack->presets, *p->ic, p->ic->to[p->active], p->active, false, p->pose, p->play);
  } catch (const std::bad_alloc&) {
    rest(p);
    return;
  }
  p->playing = true;
  p->time = 0;
  p->direction = 1;
}

bool tweenAdvance(TweenPlayer* p, uint32_t ms) {
  if (!p) return false;
  if (p->playing) {
    p->time += (int32_t)ms * p->direction;
    if (p->time >= p->play.duration || (p->time <= 0 && p->direction < 0)) {
      const bool rewind = p->direction < 0;
      const int64_t clock = p->clock;
      rest(p);
      if (rewind && p->active && !p->ic->cycle.tracks.empty()) {
        p->clock = clock;
        sample(p->ic->cycle, clock, true, p->pose);
      }
    } else {
      sample(p->play, p->time, false, p->pose);
    }
    return true;
  }
  if (p->active && !p->ic->cycle.tracks.empty()) {
    p->clock += ms;
    sample(p->ic->cycle, p->clock, true, p->pose);
    return true;
  }
  return false;
}

bool tweenPlaying(const TweenPlayer* p) { return p && p->playing; }

bool tweenMoving(const TweenPlayer* p) {
  return p && (p->playing || (p->active && !p->ic->cycle.tracks.empty()));
}

static uint32_t s_renders = 0, s_renderMaxUs = 0;
static uint64_t s_renderUs = 0;

void tweenStats(uint32_t& renders, uint32_t& avgUs, uint32_t& maxUs) {
  renders = s_renders;
  avgUs = s_renders ? (uint32_t)(s_renderUs / s_renders) : 0;
  maxUs = s_renderMaxUs;
  s_renders = s_renderMaxUs = 0;
  s_renderUs = 0;
}

void tweenRender(const TweenPlayer* p, uint8_t* argb, int px, uint32_t offRgb, uint32_t accentRgb) {
  const uint32_t t0 = micros();
  memset(argb, 0, (size_t)px * px * 4);
  if (!p) return;
  const Icon& ic = *p->ic;
  Aff own[MAX_PARTS];
  for (size_t i = 0; i < ic.parts.size(); i++) own[i] = partAff(ic.parts[i], p->pose[i]);
  for (size_t i = 0; i < ic.parts.size(); i++) {
    const Part& part = ic.parts[i];
    const Pose& q = p->pose[i];
    const float alpha = fminf(1, fmaxf(0, q.v[CA]));
    if (alpha <= 0) continue;
    // Parent first, one level (SPEC 3.2).
    const Aff m = part.parent >= 0 ? mul(own[part.parent], own[i]) : own[i];
    const float c = fminf(1, fmaxf(0, q.v[CC]));
    auto rgbOf = [&](const Col& col) {
      return col.kind == COL_ACCENT ? accentRgb : col.kind == COL_OFF ? offRgb : col.rgb;
    };
    float colAmt = 1, eraseAmt = 0;
    uint32_t rgb;
    if (part.from.kind == COL_ERASE && part.to.kind == COL_ERASE) {
      colAmt = 0; eraseAmt = 1; rgb = 0;
    } else if (part.from.kind == COL_ERASE) {
      colAmt = c; eraseAmt = 1 - c; rgb = rgbOf(part.to);
    } else if (part.to.kind == COL_ERASE) {
      colAmt = 1 - c; eraseAmt = c; rgb = rgbOf(part.from);
    } else {
      rgb = blend(rgbOf(part.from), rgbOf(part.to), c);
    }
    // A wipe moves its clip rectangle with the pose; the glyph stays at rest.
    Aff wipeInv;
    const bool wipe = part.wipe && invert(m, wipeInv);
    drawPart(part, wipe ? Aff{1, 0, 0, 1, 0, 0} : m, wipe ? &wipeInv : nullptr, argb, px, alpha, colAmt, eraseAmt, rgb);
  }
  const uint32_t us = micros() - t0;
  s_renders++;
  s_renderUs += us;
  if (us > s_renderMaxUs) s_renderMaxUs = us;
}

// The rule for "is the thing this icon shows active": the pack's own state words first,
// then the domain's usual on / off for in-between states and icons used on another domain.
bool tweenStateActive(const TweenHa& ha, const String& domain, const String& state, const String& hvacAction) {
  if (!state.length() || state == "unavailable" || state == "unknown") return false;
  if (tweenReadsAttr(ha, domain)) return ha.stateFrom == "hvac_action" && hvacAction == ha.active;
  if (state == ha.active) return true;
  if (state == ha.rest) return false;
  if (domain == "lock") return state == "unlocked" || state == "unlocking" || state == "open" || state == "opening";
  if (domain == "cover" || domain == "valve") return state == "open" || state == "opening";
  if (domain == "media_player") return state == "playing" || (ha.active == "on" && state != "off" && state != "standby");
  if (domain == "climate" || domain == "water_heater") return state != "off";
  if (domain == "alarm_control_panel") {
    // The icons for one mode, and "triggered", stand for that state alone.
    if (ha.domain == domain && ha.active != "armed_away") return false;
    return state != "disarmed" && state != "disarming";
  }
  if (domain == "assist_satellite") return state != "idle";
  if (domain == "todo") return atoi(state.c_str()) > 0;  // the number of open items
  if (domain == "vacuum") return state == "cleaning";
  return state == "on" || state == "home";
}

bool tweenReadsAttr(const TweenHa& ha, const String& domain) { return ha.stateFrom.length() && domain == ha.domain; }

}  // namespace deck
