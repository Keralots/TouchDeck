// Guition deck: Bambu LAN printers. See deck_bambu.h.
#include "deck_bambu.h"
#include "lang/lang.h"
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <mbedtls/ssl.h>
#include <algorithm>
#include <cerrno>
#include <lwip/sockets.h>
#include <new>
#include "deck_bambu_ha.h"
#include "tls_psram.h"
#include "psram_json.h"

namespace deck {
namespace {

constexpr size_t RX_SIZE = 65536;
constexpr uint32_t STACK_SIZE = 10240;

SemaphoreHandle_t mutex() {
  static StaticSemaphore_t storage;
  static SemaphoreHandle_t handle = xSemaphoreCreateMutexStatic(&storage);
  return handle;
}
struct Lock {
  Lock() { xSemaphoreTake(mutex(), portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mutex()); }
};

struct Slot {
  PrinterConn conn;
  bool powered = false;
  uint32_t generation = 0;
  PrinterState* state = nullptr;  // worker-owned snapshot, copied under the lock
  PrinterLink link = PRN_OFF;
  char err[48] = "";
  int8_t light = -1;
};
Slot s_slots[PRN_MAX];
TaskHandle_t s_task = nullptr;
bool s_hold = false;  // printersHold: sessions closed, worker stopped
uint32_t s_version = 1, s_generation = 0;
volatile uint32_t s_stackFree = 0;  // worker's stack high water mark

bool current(int index, uint32_t generation) {
  Lock lock;
  return s_slots[index].powered && s_slots[index].generation == generation;
}

// Keeps the mbedTLS code (or errno for a failed write) that the library only
// logs when it drops a session. available() mirrors the library's own check.
class TlsClient : public WiFiClientSecure {
 public:
  int code = 0, sockErr = 0;
  int available() override {
    if (!_connected) return WiFiClientSecure::available();
    const int peeked = sslclient->peek_buf >= 0;
    const int ret = mbedtls_ssl_read(&sslclient->ssl_ctx, nullptr, 0);
    if (ret < 0 && ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE) {
      note(ret);
      stop();
      return peeked;
    }
    return (int)mbedtls_ssl_get_bytes_avail(&sslclient->ssl_ctx) + peeked;
  }
  int read(uint8_t* buf, size_t size) override {
    const int res = WiFiClientSecure::read(buf, size);
    if (res < 0 && res != -1) note(res);
    return res;
  }
  size_t write(const uint8_t* buf, size_t size) override {
    errno = 0;
    const size_t sent = WiFiClientSecure::write(buf, size);
    if (size && !sent && !_connected && !code) sockErr = errno;
    return sent;
  }
  int read() override { return WiFiClientSecure::read(); }
  size_t write(uint8_t b) override { return write(&b, 1); }
  void clear() { code = sockErr = 0; }

 private:
  void note(int ret) {
    if (code) return;
    code = ret;
    sockErr = errno;
  }
};

// Assemble large reports without making PubSubClient wait for their next fragment.
// Only small control packets pass through its internal buffer.
class MqttRxClient : public Client {
 public:
  using Handler = void (*)(void*, const char*, const uint8_t*, size_t);
  MqttRxClient(TlsClient& tls, int index, uint32_t generation)
      : _tls(tls), _index(index), _generation(generation) {}
  ~MqttRxClient() { heap_caps_free(_packet); }
  bool begin(Handler handler, void* context) {
    _handler = handler;
    _context = context;
    _packet = (uint8_t*)heap_caps_malloc(RX_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return _packet != nullptr;
  }
  int connect(IPAddress ip, uint16_t port) override {
    reset();
    error = nullptr;
    _tls.clear();
    return current(_index, _generation) ? _tls.connect(ip, port, 3000) : 0;
  }
  int connect(const char* host, uint16_t port) override {
    reset();
    error = nullptr;
    _tls.clear();
    return current(_index, _generation) ? _tls.connect(host, port, 3000) : 0;
  }
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* data, size_t n) override {
    return current(_index, _generation) ? _tls.write(data, n) : 0;
  }
  int available() override {
    pump();
    if (_passPos == _passLen) vTaskDelay(1);  // CONNECT polls available() until CONNACK
    return (int)(_passLen - _passPos);
  }
  int read() override { return _passPos < _passLen ? _pass[_passPos++] : -1; }
  int read(uint8_t* data, size_t n) override {
    n = std::min(n, _passLen - _passPos);
    if (!n) return -1;
    memcpy(data, _pass + _passPos, n);
    _passPos += n;
    return (int)n;
  }
  int peek() override { return _passPos < _passLen ? _pass[_passPos] : -1; }
  void flush() override { _tls.flush(); }
  void stop() override { reset(); _tls.stop(); }
  uint8_t connected() override { return _tls.connected(); }
  operator bool() override { return connected(); }
  const char* error = nullptr;
  bool subscribed = false;

 private:
  void reset() {
    _headerLen = 0;
    _body = false;
    _passPos = _passLen = 0;
    subscribed = false;
  }
  void fail(const char* reason) { stop(); error = reason; }
  void pump() {
    if (!_packet || _passPos < _passLen) return;
    if (!current(_index, _generation)) { stop(); return; }
    if (_headerLen && millis() - _started > 10000) { fail("Incomplete MQTT packet"); return; }
    size_t budget = 8192;
    while (budget && _passPos == _passLen) {
      const int available = _tls.available();
      if (available <= 0) return;
      if (!_body) {
        const int c = _tls.read();
        if (c < 0) return;
        --budget;
        _header[_headerLen++] = (uint8_t)c;
        if (_headerLen == 1) {
          _remaining = 0;
          _multiplier = 1;
          _started = millis();
          continue;
        }
        _remaining += (c & 127) * _multiplier;
        _multiplier *= 128;
        if (c & 128) {
          if (_headerLen == 5) { fail("Invalid MQTT length"); return; }
          continue;
        }
        const bool publish = (_header[0] >> 4) == 3;
        if (_remaining > (publish ? RX_SIZE : sizeof(_pass) - _headerLen)) {
          fail("MQTT packet exceeds buffer");
          return;
        }
        if (publish && (_header[0] & 6)) { fail("Unexpected MQTT QoS"); return; }
        _got = 0;
        _body = true;
      } else {
        const size_t n = std::min(budget, std::min((size_t)available, (size_t)(_remaining - _got)));
        const int got = _tls.read(_packet + _got, n);
        if (got <= 0) return;
        _got += got;
        budget -= got;
      }
      if (_body && _got == _remaining) { finish(); return; }
    }
  }
  void finish() {
    const uint8_t type = _header[0] >> 4;
    if (type == 3) {
      const size_t topicLen = _remaining >= 2 ? (_packet[0] << 8) | _packet[1] : 0;
      if (!topicLen || topicLen >= 128 || topicLen + 2 > _remaining) {
        fail("Invalid MQTT topic");
        return;
      }
      char topic[128];
      memcpy(topic, _packet + 2, topicLen);
      topic[topicLen] = 0;
      if (_handler) _handler(_context, topic, _packet + 2 + topicLen, _remaining - 2 - topicLen);
    } else {
      if (type == 9) {
        if (_remaining != 3 || _packet[2] != 0) { fail("MQTT subscription refused"); return; }
        subscribed = true;
      }
      memcpy(_pass, _header, _headerLen);
      memcpy(_pass + _headerLen, _packet, _remaining);
      _passPos = 0;
      _passLen = _headerLen + _remaining;
    }
    _headerLen = 0;
    _body = false;
  }
  TlsClient& _tls;
  int _index;
  uint32_t _generation;
  Handler _handler = nullptr;
  void* _context = nullptr;
  uint8_t* _packet = nullptr;
  uint8_t _header[5], _headerLen = 0, _pass[64];
  size_t _passPos = 0, _passLen = 0;
  uint32_t _remaining = 0, _multiplier = 1, _got = 0, _started = 0;
  bool _body = false;
};

struct TrayNames {
  char type[24] = "", brand[24] = "";
};

// AMS 3H readings per zone_info entry, kept across partial reports; zone 0 is the heated one.
constexpr int AMS_ZONES = 4;
struct AmsZone {
  bool seen = false;
  bool known = false;  // slots reported at least once
  uint16_t slots = 0;  // bit per slot
  uint8_t humidity = 255;
  float temp = NAN;
};

struct Session {
  PrinterConn conn;
  int index;
  uint32_t generation;
  TlsClient tls;
  MqttRxClient io;
  PubSubClient mqtt;
  PrinterState state{}, snapshot{};
  bool ready = false, connected = false, gotReport = false, secondLight = false, ctcSeen = false;
  uint32_t nextTry = 0, backoff = 5000, connectedMs = 0, lastPush = 0, sequence = 0;
  uint32_t lastCore = 0;
  uint16_t snow[2] = {0xffff, 0xffff};
  bool snowSeen[2] = {false, false};
  uint16_t trayNow = 255;
  bool trayNowLast = false;  // single nozzle: tray_now came after the cached snow
  TrayNames trayNames[PRN_AMS_UNITS][PRN_AMS_SLOTS], extNames;
  char taskId[32] = "";
  HmsBaseline hmsBase;
  bool printErrorSeen = false;
  uint32_t ctrlMs = 0;  // last control publish, for refusals of our own commands
  bool gearSeen = false;  // fan_gear reported: the 0-15 fan fields are ignored from then on
  uint32_t airduct = 0;   // device.airduct.parts func codes seen, bit per func
  uint16_t drySet[PRN_AMS_UNITS] = {}, dryLongest[PRN_AMS_UNITS] = {};  // printerDryTotal, by ams[] index
  AmsZone zones[PRN_AMS_UNITS][AMS_ZONES];
  Session(const PrinterConn& c, int i, uint32_t gen)
      : conn(c), index(i), generation(gen), io(tls, i, gen), mqtt(io) {}
  ~Session() { io.stop(); }
};

void publishState(Session& c) {
  Lock lock;
  Slot& slot = s_slots[c.index];
  if (!slot.powered || slot.generation != c.generation) return;
  c.snapshot = c.state;
  slot.state = &c.snapshot;
  ++s_version;
}

void link(Session& c, PrinterLink value, const char* error = "") {
  if (c.state.link == value && strcmp(c.state.err, error) == 0) return;
  c.state.link = value;
  strlcpy(c.state.err, error, sizeof(c.state.err));
  publishState(c);
}

// A JSON number, or a string holding one in full (reports send both): "bad" is no 0.
bool number(JsonVariantConst value) {
  if (value.is<double>()) return true;
  const char* s = value.as<const char*>();
  if (!s || !*s) return false;
  char* end;
  strtod(s, &end);
  return end != s && !*end;
}
long integer(JsonVariantConst value) { return value.as<long>(); }

// Reject malformed AMS ids so they cannot overwrite entry zero.
bool intOf(JsonVariantConst v, long& out) {
  if (v.is<long>()) {
    out = v.as<long>();
    return true;
  }
  const JsonString str = v.as<JsonString>();
  const char* s = str.c_str();
  if (!s) return false;
  const char first = s[*s == '-' ? 1 : 0];
  if (first < '0' || first > '9') return false;
  char* end;
  errno = 0;
  const long n = strtol(s, &end, 10);
  if (errno == ERANGE || end != s + str.size()) return false;
  out = n;
  return true;
}

const char* skipSpace(const char* p, const char* end) {
  while (p < end && (*p == ' ' || *p == '\r' || *p == '\n' || *p == '\t')) ++p;
  return p;
}

// Read deep subtrees from the unchanged payload, including keys outside print.
// Quoted braces and escaped quotes must not terminate an object.
bool readObject(JsonDocument& doc, const uint8_t* data, size_t length, const char* key) {
  const char* end = (const char*)data + length;
  const size_t keyLen = strlen(key);
  for (const char* p = (const char*)data; p < end;) {
    if (*p++ != '"') continue;
    const char* name = p;
    while (p < end && *p != '"') {
      if (*p == '\\' && p + 1 < end) ++p;
      ++p;
    }
    if (p == end) return false;
    const bool match = (size_t)(p - name) == keyLen && memcmp(name, key, keyLen) == 0;
    p = skipSpace(p + 1, end);
    if (!match || p == end || *p != ':') continue;
    const char* start = skipSpace(p + 1, end);
    if (start == end || *start != '{') continue;
    p = start;
    int depth = 0;
    bool quoted = false;
    do {
      const char ch = *p++;
      if (quoted && ch == '\\' && p < end) { ++p; continue; }
      if (ch == '"') quoted = !quoted;
      else if (!quoted && ch == '{') ++depth;
      else if (!quoted && ch == '}') --depth;
    } while (p < end && depth);
    return depth == 0 && !deserializeJson(doc, start, (size_t)(p - start), DeserializationOption::NestingLimit(32));
  }
  return false;
}

void parseTray(JsonObjectConst obj, PrinterTray& tray, TrayNames& names) {
  const char* type = obj["tray_type"];
  const char* brand = obj["tray_sub_brands"];
  if (type && !*type && (!brand || !*brand)) {
    tray = PrinterTray{};
    names = TrayNames{};
    return;
  }
  if (type) strlcpy(names.type, type, sizeof(names.type));
  if (brand) strlcpy(names.brand, brand, sizeof(names.brand));
  if (type || brand) {
    const char* name = names.brand[0] ? names.brand : names.type;
    tray.present = *name != 0;
    strlcpy(tray.type, name, sizeof(tray.type));
  }
  const char* color = obj["tray_color"];
  if (!color || strlen(color) < 6) color = obj["cols"][0];
  if (color && (strlen(color) == 6 || strlen(color) == 8)) {
    char* end;
    const uint32_t rgba = strtoul(color, &end, 16);
    if (!*end) {
      const bool alpha = strlen(color) == 8;
      tray.rgb = alpha ? rgba >> 8 : rgba;
      tray.alpha = alpha ? rgba & 255 : 255;
    }
  }
  if (number(obj["remain"])) {
    const long remain = integer(obj["remain"]);
    tray.remain = remain > 0 && remain <= 100 ? remain : -1;
  }
}

void activeTray(Session& c) {
  PrinterState& s = c.state;
  uint16_t unit, slot;
  // Single nozzle: a tray_now newer than snow wins, unless its unit * 4 + slot encoding
  // cannot name a reported unit (the H3C's AMS 3H, id 32).
  // tray_now: 254/255 as they are, AMS HT ids 128+ with their only slot, else unit * 4 + slot.
  const bool ht = c.trayNow >= 128 && c.trayNow < 254;
  const uint16_t legacyUnit = c.trayNow >= 254 || ht ? c.trayNow : c.trayNow / 4;
  bool useSnow = c.snowSeen[s.activeNozzle];
  if (useSnow && c.trayNowLast && !s.dualNozzle) {
    bool legacy = c.trayNow >= 254;
    for (uint8_t i = 0; i < s.amsCount && !legacy; ++i) legacy = s.ams[i].id == legacyUnit;
    useSnow = !legacy;
  }
  if (useSnow) {
    unit = c.snow[s.activeNozzle] >> 8;
    slot = c.snow[s.activeNozzle] & 255;  // the whole byte: AMS 3H has nine slots
  } else {
    unit = legacyUnit;
    slot = ht ? 0 : c.trayNow % 4;
  }
  s.activeUnit = unit == 254 ? 254 : 255;
  s.activeSlot = 255;
  if (unit >= 254) return;
  for (uint8_t i = 0; i < s.amsCount; ++i) {
    if (!s.ams[i].present || s.ams[i].id != unit || slot >= s.ams[i].slots) continue;
    s.activeUnit = i;
    s.activeSlot = slot;
    break;
  }
}

void report(void* context, const char* topic, const uint8_t* payload, size_t length) {
  Session& c = *(Session*)context;
  if (!current(c.index, c.generation) || String(topic) != "device/" + c.conn.serial + "/report") return;
  JsonDocument filter(psramJson()), doc(psramJson()), sub(psramJson());
  JsonObject pf = filter["print"].to<JsonObject>();
  for (const char* key : {"gcode_state", "subtask_name", "task_id", "mapping", "mc_percent",
                         "mc_remaining_time", "layer_num", "total_layer_num", "spd_lvl",
                         "nozzle_temper", "nozzle_target_temper", "bed_temper",
                         "bed_target_temper", "chamber_temper", "lights_report", "stg_cur",
                         "print_error", "hms", "stat", "home_flag", "fan_gear", "cooling_fan_speed",
                         "big_fan1_speed", "big_fan2_speed", "heatbreak_fan_speed"}) pf[key] = true;
  if (filter.overflowed()) { link(c, PRN_FAILED, "No PSRAM for JSON filter"); return; }
  const auto error = deserializeJson(doc, (const char*)payload, length,
                                    DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(32));
  if (error) { link(c, PRN_FAILED, error.c_str()); return; }
  PrinterState& s = c.state;
  JsonObjectConst p = doc["print"];
  bool core = false;
  bool snowUpdated[2] = {};
  if (readObject(sub, payload, length, "extruder")) {
    JsonArrayConst info = sub["info"];
    if (info.size() >= 2) s.dualNozzle = true;
    for (JsonObjectConst entry : info) if (integer(entry["id"]) == 1) s.dualNozzle = true;
    if (s.dualNozzle && number(sub["state"])) {
      s.activeNozzle = (sub["state"].as<uint32_t>() >> 4) & 15;
      if (s.activeNozzle > 1) s.activeNozzle = 0;
    }
    for (JsonObjectConst entry : info) {
      if (!number(entry["id"])) continue;
      const long id = integer(entry["id"]);
      if (id < 0 || id > 1) continue;
      if (number(entry["temp"])) {
        const uint32_t packed = entry["temp"].as<uint32_t>();
        s.nozzle[id] = packed & 0xffff;
        s.nozzleTarget[id] = packed >> 16;
        core = true;
      }
      if (number(entry["snow"])) {
        c.snow[id] = entry["snow"].as<uint16_t>();
        c.snowSeen[id] = true;
        if (id == 0) c.trayNowLast = false;
        snowUpdated[id] = true;
      }
    }
  }
  sub.clear();
  if (readObject(sub, payload, length, "ctc") && number(sub["info"]["temp"])) {
    s.chamber = sub["info"]["temp"].as<uint32_t>() & 0xffff;
    c.ctcSeen = true;
    core = true;
  }
  sub.clear();
  if (readObject(sub, payload, length, "ams")) {
    JsonArrayConst units = sub["ams"];
    if (!units.isNull() && units.size() == 0) {
      s.amsCount = 0;
      for (auto& unit : s.ams) unit = PrinterAmsUnit{};
      for (auto& unit : c.trayNames) for (auto& names : unit) names = TrayNames{};
      memset(c.drySet, 0, sizeof(c.drySet));
      memset(c.dryLongest, 0, sizeof(c.dryLongest));
      for (auto& unit : c.zones) for (auto& zone : unit) zone = AmsZone{};
    }
    for (JsonObjectConst obj : units) {
      if (!number(obj["id"])) continue;
      const long id = integer(obj["id"]);
      if (id < 0 || id >= 254) continue;
      uint8_t index = 0;
      while (index < s.amsCount && s.ams[index].id != id) ++index;
      if (index == PRN_AMS_UNITS) continue;
      if (index == s.amsCount) {
        ++s.amsCount;
        s.ams[index] = PrinterAmsUnit{};
        c.drySet[index] = c.dryLongest[index] = 0;
        for (auto& zone : c.zones[index]) zone = AmsZone{};
        s.ams[index].id = id;
        s.ams[index].slots = id >= 128 ? 1 : 4;
      }
      PrinterAmsUnit& unit = s.ams[index];
      unit.present = true;
      if (number(obj["humidity_raw"])) {
        const long rh = integer(obj["humidity_raw"]);
        unit.humidity = rh >= 0 && rh <= 100 ? rh : 255;
      }
      if (number(obj["temp"])) unit.temp = obj["temp"].as<float>();
      auto drying = [&](JsonObjectConst src) {
        JsonObjectConst dry = src["dry_setting"];
        if (number(dry["dry_duration"]))  // hours
          c.drySet[index] = constrain(integer(dry["dry_duration"]), 0L, 1092L) * 60;
        if (number(dry["dry_temperature"])) unit.dryTemp = constrain(integer(dry["dry_temperature"]), 0L, 255L);
        if (number(src["dry_time"])) {
          const uint16_t left = constrain(integer(src["dry_time"]), 0L, 65535L);
          // A finished cycle's settings must not show in the next one before it reports its own.
          if (!left) c.dryLongest[index] = c.drySet[index] = unit.dryTemp = 0;
          else if (!unit.dryRemainMin || left > c.dryLongest[index]) c.dryLongest[index] = left;
          unit.dryRemainMin = left;
        }
      };
      drying(obj);
      const bool canGrow = unit.id >= 4 && unit.id < 128;
      for (JsonObjectConst tray : obj["tray"].as<JsonArrayConst>()) {
        long id;
        if (!intOf(tray["id"], id) || id < 0 || id >= PRN_AMS_SLOTS) continue;
        if (canGrow && id >= unit.slots) unit.slots = id + 1;  // AMS 3H: nine
        if (id < unit.slots) parseTray(tray, unit.tray[id], c.trayNames[index][id]);
      }
      // AMS 3H keeps its readings in zone_info: the heated zone 0 holds the slots being
      // dried and the timer, the rest sit in another zone (pushall_dump-H3C.json).
      JsonArrayConst zoneList = obj["zone_info"];
      if (zoneList.size()) {
        AmsZone* zones = c.zones[index];
        uint16_t listed = 0, covered = 0;
        for (JsonObjectConst z : zoneList) {
          long zid;
          if (!intOf(z["zone_id"], zid) || zid < 0 || zid >= AMS_ZONES) continue;
          AmsZone& zone = zones[zid];
          zone.seen = true;
          listed |= 1u << zid;
          JsonArrayConst slots = z["zone_slots"];
          if (!slots.isNull()) {
            uint16_t mask = 0;
            for (JsonVariantConst v : slots) {
              long slot;
              if (intOf(v, slot) && slot >= 0 && slot < PRN_AMS_SLOTS) mask |= 1u << slot;
            }
            if (mask || !slots.size()) {
              zone.slots = mask;
              zone.known = true;
            }
            covered |= mask;  // Only this report can prove another zone is gone.
          }
          if (number(z["humidity_raw"])) {
            const long rh = integer(z["humidity_raw"]);
            zone.humidity = rh >= 0 && rh <= 100 ? rh : 255;
          }
          if (number(z["temp"])) zone.temp = z["temp"].as<float>();
          if (zid == 0) drying(z);  // zone 1 repeats the timer with no setting
        }
        for (int b = PRN_AMS_SLOTS - 1; b >= 0 && canGrow; b--)
          if (covered >> b & 1) {
            unit.slots = max<uint8_t>(unit.slots, b + 1);
            break;
          }
        // A zone the report leaves out is gone once the listed zones hold its slots (one
        // idle zone with every slot); a lone partial zone keeps the others.
        uint16_t others = 0;
        bool unknown = false;  // a zone whose slots were never reported cannot be proven gone
        for (int z = 0; z < AMS_ZONES; z++)
          if (!(listed >> z & 1) && zones[z].seen) {
            others |= zones[z].slots;
            unknown |= !zones[z].known;
          }
        if (covered && !unknown && !(others & ~covered)) {
          for (int z = 0; z < AMS_ZONES; z++) {
            if ((listed >> z & 1) || !zones[z].seen) continue;
            zones[z] = AmsZone{};
            if (z == 0) unit.dryRemainMin = c.dryLongest[index] = c.drySet[index] = unit.dryTemp = 0;
          }
        }
        unit.dryMask = unit.dryRemainMin && zones[0].seen ? zones[0].slots : 0;
        // The unit reads as its storage zone: the one with most slots, not the heated one while it dries.
        int best = -1;
        for (int pass = 0; pass < 2 && best < 0; pass++)
          for (int z = 0; z < AMS_ZONES; z++) {
            if (!zones[z].seen || (pass == 0 && z == 0 && unit.dryMask)) continue;
            if (best < 0 || __builtin_popcount(zones[z].slots) > __builtin_popcount(zones[best].slots)) best = z;
          }
        if (best >= 0) {
          unit.humidity = zones[best].humidity;
          unit.temp = zones[best].temp;
        }
      }
      if (!unit.dryRemainMin) unit.dryMask = 0;
      unit.dryTotalMin = printerDryTotal(unit.dryRemainMin, c.drySet[index], c.dryLongest[index]);
    }
    if (number(sub["tray_now"])) {
      c.trayNow = sub["tray_now"].as<uint16_t>();
      if (!s.dualNozzle && !snowUpdated[0]) c.trayNowLast = true;  // weighed in activeTray
    }
  }
  sub.clear();
  if (readObject(sub, payload, length, "vt_tray")) {
    parseTray(sub.as<JsonObjectConst>(), s.ext, c.extNames);
    s.extPresent = s.ext.present;
  }
  activeTray(c);
  char stateBefore[sizeof(s.gcodeState)];
  strlcpy(stateBefore, s.gcodeState, sizeof(stateBefore));
  if (p["gcode_state"].is<const char*>()) {
    strlcpy(s.gcodeState, p["gcode_state"], sizeof(s.gcodeState));
    core = true;
  }
  if (p["subtask_name"].is<const char*>()) {
    const char* name = p["subtask_name"];
    if (strncmp(s.job, name, sizeof(s.job) - 1)) s.mapCount = 0;
    strlcpy(s.job, name, sizeof(s.job));
    core = true;
  }
  if (!p["task_id"].isNull()) {
    const String id = p["task_id"].as<String>();
    if (c.taskId[0] && id != c.taskId) s.mapCount = 0;
    strlcpy(c.taskId, id.c_str(), sizeof(c.taskId));
  }
  if (p["mapping"].is<JsonArrayConst>()) {
    s.mapCount = 0;
    for (JsonVariantConst value : p["mapping"].as<JsonArrayConst>()) {
      if (!number(value)) continue;
      const long raw = integer(value);
      if (raw >= 0 && raw < 65535 && s.mapCount < PRN_MAP_MAX) s.map[s.mapCount++] = raw;
    }
  }
  auto mergeInt = [&](const char* key, auto& out, long limit) {
    if (number(p[key])) { out = constrain(integer(p[key]), 0L, limit); core = true; }
  };
  auto mergeTemp = [&](const char* key, float& out) {
    if (number(p[key])) { out = p[key].as<float>(); core = true; }
  };
  mergeInt("mc_percent", s.progress, 100);
  mergeInt("mc_remaining_time", s.remainingMin, 65535);
  mergeInt("layer_num", s.layer, 65535);
  mergeInt("total_layer_num", s.totalLayers, 65535);
  mergeInt("spd_lvl", s.speedLevel, 4);
  if (number(p["stg_cur"])) {
    const long stage = integer(p["stg_cur"]);
    s.stage = stage < 0 || stage >= 255 ? -1 : stage;
    core = true;
  }
  if (!s.dualNozzle) {
    mergeTemp("nozzle_temper", s.nozzle[0]);
    mergeTemp("nozzle_target_temper", s.nozzleTarget[0]);
  }
  mergeTemp("bed_temper", s.bed);
  mergeTemp("bed_target_temper", s.bedTarget);
  // P1 reports a bogus chamber value. Only known X1 sensors use this field.
  if (!c.ctcSeen && (c.conn.serial.startsWith("00M") || c.conn.serial.startsWith("03W")))
    mergeTemp("chamber_temper", s.chamber);
  for (JsonObjectConst light : p["lights_report"].as<JsonArrayConst>()) {
    const char* node = light["node"] | "";
    const char* mode = light["mode"];
    if (!strcmp(node, "chamber_light") && mode) s.light = strcmp(mode, "off") ? 1 : 0;
    if (!strcmp(node, "chamber_light2")) c.secondLight = true;
  }
  // Fans, as BambuHelper reads them: fan_gear packs part / aux / chamber PWM, older
  // firmware sends 0-15 fields, airduct printers (H2C, X2D, H3C) exact % per func.
  // Gear and 0-15 values in the printer screen's 10 % steps.
  sub.clear();
  const bool duct = readObject(sub, payload, length, "airduct");
  JsonArrayConst parts = duct ? sub["parts"].as<JsonArrayConst>() : JsonArrayConst();
  for (JsonObjectConst part : parts)
    if (number(part["func"]) && integer(part["func"]) >= 0 && integer(part["func"]) < 32)
      c.airduct |= 1u << integer(part["func"]);
  const bool gear = number(p["fan_gear"]);
  const uint32_t g = gear ? p["fan_gear"].as<uint32_t>() : 0;
  if (gear) c.gearSeen = true;
  static const char* const kLegacy[] = {"cooling_fan_speed", "big_fan1_speed", "big_fan2_speed"};
  for (int f = FAN_PART; f <= FAN_CHAMBER; f++) {
    if (f == FAN_CHAMBER && (c.airduct & (1u << 10))) continue;  // H3C: a real chamber fan in airduct
    if (gear) s.fan[f] = ((g >> (8 * f) & 255) * 10 + 127) / 255 * 10;
    else if (!c.gearSeen && number(p[kLegacy[f]])) s.fan[f] = constrain(integer(p[kLegacy[f]]), 0L, 15L) * 2 / 3 * 10;
    else continue;
    core = true;
  }
  if (number(p["heatbreak_fan_speed"])) {
    s.fan[FAN_HEATBREAK] = constrain(integer(p["heatbreak_fan_speed"]), 0L, 15L) * 2 / 3 * 10;
    core = true;
  }
  for (JsonObjectConst part : parts) {
    if (!number(part["func"]) || !number(part["state"])) continue;
    const long func = integer(part["func"]);
    long state = integer(part["state"]);
    if (func == 10 && (state < 0 || (state &= 0xFF) > 100)) continue;  // H3C: % in the low byte (ha-bambulab)
    const uint8_t pct = constrain(state, 0L, 100L);
    switch (func) {
      case 0: s.fan[FAN_PART] = pct; break;
      case 1: case 5: s.fan[FAN_AUX] = pct; break;  // H2C aux, X2D left aux
      case 2: s.fan[FAN_EXHAUST] = pct; break;
      case 6: s.fan[FAN_AUX_RIGHT] = pct; break;
      case 10: s.fan[FAN_CHAMBER] = pct; break;
      default: continue;
    }
    core = true;
  }
  // Door sensor (BambuHelper): H2 dual nozzle and P2S in "stat", X1C / X1E in home_flag; P1 / A1 have none.
  const bool homeFlagDoor = c.conn.serial.startsWith("00M") || c.conn.serial.startsWith("03W");
  if (homeFlagDoor && number(p["home_flag"]))
    s.door = ((int64_t)p["home_flag"].as<double>() >> 23) & 1;
  else if (!homeFlagDoor && (s.dualNozzle || c.conn.serial.startsWith("22E")) && p["stat"].is<const char*>())
    s.door = (strtoull(p["stat"], nullptr, 16) & 0x00800000ULL) ? 1 : 0;
  if (p["print_error"].is<uint32_t>()) {
    const uint32_t pe = p["print_error"].as<uint32_t>();
    if (pe != s.printError) s.printErrorFresh = c.printErrorSeen && pe;
    s.printError = pe;
    s.printErrorKnown = true;
    c.printErrorSeen = true;
  }
  printerCancelTrack(s, stateBefore);
  if (p["hms"].is<JsonArrayConst>()) {
    uint64_t keys[32];
    size_t n = 0;
    for (JsonObjectConst e : p["hms"].as<JsonArrayConst>())
      if (n < 32 && e["attr"].is<uint32_t>() && e["code"].is<uint32_t>())
        keys[n++] = hmsKey(e["attr"].as<uint32_t>(), e["code"].as<uint32_t>());
    HmsContext ctx;
    ctx.doorShown = s.door >= 0;
    ctx.ownCommandRecent = c.ctrlMs && millis() - c.ctrlMs < HMS_OWN_CMD_MS;
    hmsReport(s, c.hmsBase, keys, n, ctx);
    s.hmsKnown = true;
  }
  s.lastReportMs = millis();
  if (core) c.lastCore = s.lastReportMs;
  c.gotReport = true;
  c.backoff = 5000;
  if (c.io.subscribed) { s.link = PRN_ONLINE; s.err[0] = 0; }
  publishState(c);
}

bool pushall(Session& c) {
  char payload[128];
  snprintf(payload, sizeof(payload),
           "{\"pushing\":{\"sequence_id\":\"%lu\",\"command\":\"pushall\",\"version\":1,\"push_target\":1}}",
           (unsigned long)c.sequence++);
  const bool ok = c.mqtt.publish(("device/" + c.conn.serial + "/request").c_str(), payload);
  if (ok) c.lastPush = millis();
  return ok;
}

bool sendLight(Session& c, const char* node, bool on) {
  char payload[240];
  snprintf(payload, sizeof(payload),
           "{\"system\":{\"sequence_id\":\"%lu\",\"command\":\"ledctrl\",\"led_node\":\"%s\","
           "\"led_mode\":\"%s\",\"led_on_time\":500,\"led_off_time\":500,\"loop_times\":0,\"interval_time\":0}}",
           (unsigned long)c.sequence++, node, on ? "on" : "off");
  return c.mqtt.publish(("device/" + c.conn.serial + "/request").c_str(), payload);
}

// Whether anything lives at the address, told apart from a printer that refuses or fails the
// handshake. A device on the LAN answers in milliseconds, also with a refusal.
bool hostAnswers(const IPAddress& ip) {
  const int fd = lwip_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) return true;  // unknown: keep the error
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  sockaddr_in to = {};
  to.sin_family = AF_INET;
  to.sin_port = htons(8883);
  to.sin_addr.s_addr = ip;
  int err = 0;
  if (lwip_connect(fd, (sockaddr*)&to, sizeof(to)) < 0) {
    err = errno;
    if (err == EINPROGRESS) {
      fd_set set;
      FD_ZERO(&set);
      FD_SET(fd, &set);
      timeval tv = {1, 0};
      socklen_t len = sizeof(err);
      if (select(fd + 1, nullptr, &set, nullptr, &tv) <= 0) err = ETIMEDOUT;
      else if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) < 0) err = 0;
    }
  }
  lwip_close(fd);
  return err != ETIMEDOUT && err != EHOSTUNREACH && err != ENETUNREACH && err != EHOSTDOWN && err != ECONNABORTED;
}

void failed(Session& c, const char* error, PrinterLink as = PRN_FAILED) {
  char text[sizeof(c.state.err)];
  if (c.tls.code) snprintf(text, sizeof(text), "%s (TLS -0x%04X)", error, -c.tls.code);
  else if (c.tls.sockErr) snprintf(text, sizeof(text), "%s (errno %d)", error, c.tls.sockErr);
  else strlcpy(text, error, sizeof(text));
  error = text;
  c.io.stop();
  c.tls.clear();
  c.connected = false;
  c.nextTry = millis() + c.backoff;
  c.backoff = std::min(c.backoff * 2, (uint32_t)60000);
  {
    Lock lock;
    if (s_slots[c.index].generation == c.generation) s_slots[c.index].light = -1;
  }
  link(c, as, as == PRN_ABSENT ? "" : error);
}

void service(Session& c) {
  if (!current(c.index, c.generation)) return;
  if (!c.mqtt.connected()) {
    if (c.connected) { failed(c, c.io.error ? c.io.error : "MQTT disconnected"); return; }
    if (c.nextTry && (int32_t)(millis() - c.nextTry) < 0) return;
    if (WiFi.status() != WL_CONNECTED) { failed(c, "WiFi is offline"); return; }
    IPAddress address;
    if (!address.fromString(c.conn.ip) || !c.conn.serial.length() || !c.conn.code.length() || c.conn.serial.length() > 64) {
      failed(c, "Invalid LAN credentials");
      return;
    }
    if (c.state.link != PRN_ABSENT) link(c, PRN_CONNECTING);  // off stays off while it is tried
    c.io.stop();
    c.mqtt.setServer(address, 8883);
    char clientId[40];
    snprintf(clientId, sizeof(clientId), "touchdeck_%08lx_%d", (unsigned long)esp_random(), c.index);
    if (!c.mqtt.connect(clientId, "bblp", c.conn.code.c_str())) {
      if (c.mqtt.state() == MQTT_CONNECT_FAILED && !hostAnswers(address)) {
        failed(c, "", PRN_ABSENT);
        return;
      }
      char error[48];
      snprintf(error, sizeof(error), "MQTT connect failed (%d)", c.mqtt.state());
      failed(c, error);
      return;
    }
    if (!current(c.index, c.generation)) { c.io.stop(); return; }
    c.connected = true;
    link(c, PRN_CONNECTING);
    c.gotReport = false;
    c.connectedMs = c.lastCore = millis();
    if (!c.mqtt.subscribe(("device/" + c.conn.serial + "/report").c_str(), 0) || !pushall(c)) {
      failed(c, "MQTT subscribe/pushall failed");
      return;
    }
  }
  if (!c.mqtt.loop()) { failed(c, c.io.error ? c.io.error : "MQTT connection lost"); return; }
  const uint32_t now = millis();
  if (!c.io.subscribed && now - c.connectedMs > 10000) { failed(c, "MQTT subscription timeout"); return; }
  if (c.gotReport && c.io.subscribed && c.state.link == PRN_CONNECTING) link(c, PRN_ONLINE);
  if (now - (c.gotReport ? c.state.lastReportMs : c.connectedMs) > 90000) {
    failed(c, "No printer reports");
    return;
  }
  const bool stale = now - c.lastCore > 60000;
  if (now - c.lastPush >= (!c.gotReport || stale ? 10000u : 30000u)) {
    if (!pushall(c)) { failed(c, "Pushall publish failed"); return; }
  }
  int8_t light = -1;
  {
    Lock lock;
    Slot& slot = s_slots[c.index];
    if (slot.powered && slot.generation == c.generation) {
      light = slot.light;
      slot.light = -1;
    }
  }
  if (light >= 0) {
    c.ctrlMs = millis() | 1;
    bool ok = sendLight(c, "chamber_light", light);
    if (c.secondLight || c.state.dualNozzle) ok = sendLight(c, "chamber_light2", light) && ok;
    if (!ok) failed(c, "Light publish failed");
  }
}

void destroy(Session*& c) {
  if (!c) return;
  {
    Lock lock;
    Slot& slot = s_slots[c->index];
    if (slot.state == &c->snapshot) slot.state = nullptr;
  }
  c->~Session();
  heap_caps_free(c);
  c = nullptr;
}

void task(void*) {
  const bool tlsInstalled = tlsPsramInstall();
  Session* sessions[PRN_MAX] = {};
  uint32_t allocationRetry[PRN_MAX] = {}, seenGeneration[PRN_MAX] = {};
  uint32_t lastStackLog = millis();
  for (;;) {
    for (int i = 0; i < PRN_MAX; ++i) {
      PrinterConn conn;
      uint32_t generation;
      bool powered;
      {
        Lock lock;
        const Slot& slot = s_slots[i];
        powered = slot.powered && !s_hold;
        generation = slot.generation;
        if (powered && (!sessions[i] || sessions[i]->generation != generation)) conn = slot.conn;
      }
      if (sessions[i] && (!powered || sessions[i]->generation != generation)) destroy(sessions[i]);
      if (seenGeneration[i] != generation) { seenGeneration[i] = generation; allocationRetry[i] = 0; }
      if (powered && !sessions[i] && (!allocationRetry[i] || (int32_t)(millis() - allocationRetry[i]) >= 0)) {
        const char* error = tlsInstalled ? "No PSRAM for printer" : "TLS allocator setup failed";
        void* memory = tlsInstalled ? heap_caps_malloc(sizeof(Session), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : nullptr;
        if (memory) {
          sessions[i] = new (memory) Session(conn, i, generation);
          Session& c = *sessions[i];
          c.tls.setInsecure();
          c.tls.setHandshakeTimeout(5);
          c.tls.setTimeout(3000);
          c.mqtt.setKeepAlive(60);
          c.mqtt.setSocketTimeout(5);
          c.ready = c.io.begin(report, &c) && c.mqtt.setBufferSize(512);
          if (!c.ready) destroy(sessions[i]);
          else link(c, PRN_CONNECTING);
        }
        if (!sessions[i]) {
          allocationRetry[i] = millis() + 5000;
          Lock lock;
          Slot& slot = s_slots[i];
          if (slot.powered && slot.generation == generation) {
            slot.link = PRN_FAILED;
            strlcpy(slot.err, error, sizeof(slot.err));
            ++s_version;
          }
        }
      }
      if (sessions[i]) service(*sessions[i]);
    }
    // Release stopped sessions before allowing a replacement worker to start.
    for (int i = 0; i < PRN_MAX; ++i)
      if (sessions[i] && !current(i, sessions[i]->generation)) destroy(sessions[i]);
    bool quit = true;
    {
      Lock lock;
      for (int i = 0; i < PRN_MAX; ++i) if ((s_slots[i].powered && !s_hold) || sessions[i]) quit = false;
      if (quit) s_task = nullptr;
    }
    if (quit) break;
    if (millis() - lastStackLog >= 180000) {
      Serial.printf("[bambu] stack free minimum: %u bytes\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr));
      lastStackLog = millis();
    }
    s_stackFree = uxTaskGetStackHighWaterMark(nullptr);
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
  }
  Serial.printf("[bambu] stopped, stack free minimum: %u bytes\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  vTaskDelete(nullptr);
}

void invalidate(Slot& slot) {
  slot.generation = ++s_generation;
  slot.state = nullptr;
  slot.light = -1;
  slot.link = slot.powered ? PRN_CONNECTING : PRN_OFF;
  slot.err[0] = 0;
  ++s_version;
}

void wake() { if (s_task) xTaskNotifyGive(s_task); }

// Caller holds the lock.
bool startWorker() {
  if (s_task) return true;
  // IDF's dynamic task allocator uses internal RAM, as required by TLS.
  if (xTaskCreatePinnedToCore(task, "deck_bambu", STACK_SIZE, nullptr, 3, &s_task, 0) == pdPASS) return true;
  s_task = nullptr;
  return false;
}

}  // namespace

void printersSet(const std::vector<PrinterConn>& list) {
  const PrinterConn* wanted[PRN_MAX] = {};
  size_t count = 0;
  for (const auto& conn : list) {
    if (!conn.id.length()) continue;
    bool duplicate = false;
    for (size_t i = 0; i < count; ++i) if (wanted[i]->id == conn.id) duplicate = true;
    if (!duplicate) wanted[count++] = &conn;
    if (count == PRN_MAX) break;
  }
  Lock lock;
  bool keep[PRN_MAX] = {};
  for (size_t n = 0; n < count; ++n) {
    const auto& conn = *wanted[n];
    int index = -1;
    for (int i = 0; i < PRN_MAX; ++i) if (s_slots[i].conn.id == conn.id) index = i;
    if (index < 0) continue;
    keep[index] = true;
    Slot& slot = s_slots[index];
    if (slot.conn.ip != conn.ip || slot.conn.serial != conn.serial || slot.conn.code != conn.code) {
      slot.conn = conn;
      invalidate(slot);
    }
  }
  for (int i = 0; i < PRN_MAX; ++i) if (!keep[i] && s_slots[i].conn.id.length()) {
    s_slots[i].powered = false;
    s_slots[i].conn = PrinterConn{};
    invalidate(s_slots[i]);
  }
  for (size_t n = 0; n < count; ++n) {
    const auto& conn = *wanted[n];
    bool exists = false;
    for (const auto& slot : s_slots) if (slot.conn.id == conn.id) exists = true;
    if (exists) continue;
    for (auto& slot : s_slots) if (!slot.conn.id.length()) {
      slot.conn = conn;
      invalidate(slot);
      break;
    }
  }
  wake();
}

void printerPower(const String& id, bool on) {
  Lock lock;
  for (auto& slot : s_slots) {
    if (!id.length() || slot.conn.id != id) continue;
    if (slot.powered != on) { slot.powered = on; invalidate(slot); }
    if (on && !s_hold && !startWorker()) {
      slot.link = PRN_FAILED;
      strlcpy(slot.err, "Cannot start printer worker", sizeof(slot.err));
      ++s_version;
    }
    wake();
    break;
  }
}

bool printerPowered(const String& id) {
  if (printerHaKnown(id)) return printerHaPowered(id);
  Lock lock;
  for (const auto& slot : s_slots) if (id.length() && slot.conn.id == id) return slot.powered;
  return false;
}

bool printersBusy() {
  Lock lock;
  return s_task != nullptr;
}

void printersHold(bool hold) {
  Lock lock;
  if (s_hold == hold) return;
  s_hold = hold;
  for (auto& slot : s_slots) {
    if (!slot.powered) continue;
    invalidate(slot);
    if (hold) strlcpy(slot.err, "Paused for the wallpaper download", sizeof(slot.err));
  }
  if (!hold) {
    for (const auto& slot : s_slots)
      if (slot.powered) { startWorker(); break; }
  }
  wake();
}

bool printersLanJob() {
  Lock lock;
  for (const auto& slot : s_slots) {
    if (!slot.powered || !slot.state) continue;
    const char* st = slot.state->gcodeState;
    if (!strcmp(st, "RUNNING") || !strcmp(st, "PREPARE") || !strcmp(st, "SLICING") || !strcmp(st, "PAUSE"))
      return true;
  }
  return false;
}

bool printerRead(const String& id, PrinterState& out) {
  if (printerHaKnown(id)) return printerHaRead(id, out);
  Lock lock;
  for (const auto& slot : s_slots) {
    if (!id.length() || slot.conn.id != id || !slot.powered) continue;
    if (slot.state) out = *slot.state;
    else {
      out = PrinterState{};
      out.link = slot.link;
      strlcpy(out.err, slot.err, sizeof(out.err));
    }
    return true;
  }
  return false;
}

uint32_t printersVersion() {
  const uint32_t ha = printersHaVersion();
  Lock lock;
  return s_version + ha;
}

uint32_t printersStackFree() { return s_stackFree; }

bool printerLight(const String& id, bool on) {
  if (printerHaKnown(id)) return printerHaLight(id, on);
  Lock lock;
  for (auto& slot : s_slots) {
    if (!id.length() || slot.conn.id != id || !slot.powered || !slot.state || slot.state->link != PRN_ONLINE) continue;
    slot.light = on ? 1 : 0;
    wake();
    return true;
  }
  return false;
}

// Stage ids from BambuStudio's CURRENT_STAGE_IDS; the paused ones flip
// gcode_state to PAUSE and are left out.
const char* printerStageName(int stage) {
  switch (stage) {
    case 1: return tx(L_STG_BED_LEVELING);
    case 2: return tx(L_STG_PREHEATING_BED);
    case 3: return tx(L_STG_SWEEPING_XY);
    case 4: return tx(L_STG_CHANGING_FILAMENT);
    case 7: return tx(L_STG_HEATING_NOZZLE);
    case 8: case 19: return tx(L_STG_CALIBRATING_FLOW);
    case 9: return tx(L_STG_SCANNING_BED);
    case 10: return tx(L_STG_INSPECTING_LAYER1);
    case 11: return tx(L_STG_DETECTING_PLATE);
    case 12: case 18: return tx(L_STG_CALIBRATING_LIDAR);
    case 13: return tx(L_STG_HOMING);
    case 14: return tx(L_STG_CLEANING_NOZZLE);
    case 15: return tx(L_STG_CHECKING_TEMP);
    case 22: return tx(L_STG_UNLOADING_FILAMENT);
    case 24: return tx(L_STG_LOADING_FILAMENT);
    case 25: case 31: return tx(L_STG_MOTOR_NOISE_CALI);
    case 29: return tx(L_STG_COOLING_CHAMBER);
    case 36: return tx(L_STG_ACCURACY_CHECK);
    case 37: return tx(L_STG_ACCURACY_CALI);
    case 38: return tx(L_STG_ACCURACY_VERIFY);
    case 39: return tx(L_STG_NOZZLE_OFFSET_CALI);
    case 40: return tx(L_STG_HOT_BED_LEVELING);
    case 41: return tx(L_STG_QUICK_RELEASE_CHECK);
    case 42: return tx(L_STG_DOOR_CHECK);
    case 43: return tx(L_STG_LASER_CALI);
    case 44: return tx(L_STG_PLATFORM_CHECK);
    case 45: return tx(L_STG_CAMERA_POSITION_CHECK);
    case 46: return tx(L_STG_CAMERA_CALI);
    case 47: return tx(L_STG_BED_LEVELING_1);
    case 48: return tx(L_STG_BED_LEVELING_2);
    case 49: return tx(L_STG_HEATING_CHAMBER);
    case 50: return tx(L_STG_COOLING_BED);
    case 51: return tx(L_STG_CALI_LINES);
    case 52: return tx(L_STG_CHECKING_MATERIAL);
    case 53: return tx(L_STG_LIVE_CAMERA_CALI);
    case 54: return tx(L_STG_WAITING_FOR_BED);
    case 55: return tx(L_STG_MATERIAL_POSITION_CHECK);
    case 56: return tx(L_STG_CUTTER_OFFSET_CALI);
    case 57: return tx(L_STG_MEASURING_SURFACE);
    case 58: return tx(L_STG_THERMAL_PRECONDITION);
    case 59: return tx(L_STG_HOMING_BLADE);
    case 60: return tx(L_STG_CAMERA_OFFSET_CALI);
    case 61: return tx(L_STG_BLADE_POSITION_CALI);
    case 62: return tx(L_STG_HOTEND_TEST);
    case 63: return tx(L_STG_CHAMBER_TEMP_WAIT);
    case 64: return tx(L_STG_PREPARING_HOTEND);
    case 65: return tx(L_STG_NOZZLE_CLUMP_CALI);
    case 66: return tx(L_STG_PURIFYING_AIR);
    case 67: return tx(L_STG_ROTARY_MEASURE);
    case 68: return tx(L_STG_MOVING_TO_PURGE);
    case 69: return tx(L_STG_COOLING_NOZZLE);
    case 70: return tx(L_STG_CENTERING_HEAD);
    case 71: return tx(L_STG_ARC_FITTING);
    case 72: return tx(L_STG_HOTEND_DETECT);
    case 73: return tx(L_STG_PLATE_ALIGN_CHECK);
    case 74: return tx(L_STG_FOREIGN_OBJECT_CHECK);
    case 75: return tx(L_STG_BED_UNDERSIDE_CHECK);
    case 76: return tx(L_STG_PRE_EXTRUDING);
    case 77: return tx(L_STG_PREPARING_AMS);
    default: return nullptr;
  }
}

}  // namespace deck
