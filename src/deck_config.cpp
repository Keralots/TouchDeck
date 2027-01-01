// Guition deck configuration loader. See deck_config.h for the schema.
#include "deck_config.h"
#include "deck_bambu.h"
#include "deck_ha.h"
#include "deck_wall.h"
#include "config.h"
#include "settings.h"
#include "psram_json.h"
#include <ArduinoJson.h>
#include <LittleFS.h>

namespace deck {
namespace {

const char* const CONFIG_PATH = "/deck.json";

// Built-in starter deck: everything on it works before anything is set up.
// The PC tile and page come with the companion.
#define CELL(x, y, w, h) "{\"x\":" #x ",\"y\":" #y ",\"w\":" #w ",\"h\":" #h "}"
#if BOARD_GRID_MAX > 6
#define POS(large, small, portrait) "\"pos\":{\"landscape\":" large ",\"portrait\":" portrait "}"
#define START_GRID "\"layouts\":{\"landscape\":{\"cols\":6,\"rows\":4},\"portrait\":{\"cols\":4,\"rows\":6}}"
#define COMPANION "Companion app"
#else
#define POS(large, small, portrait) "\"pos\":{\"landscape\":" small ",\"portrait\":" portrait "}"
#define START_GRID "\"layouts\":{\"landscape\":{\"cols\":4,\"rows\":4},\"portrait\":{\"cols\":4,\"rows\":6}}"
#define COMPANION "App"
#endif
const char kDefaultDeck[] PROGMEM =
    R"({"schema":1,"theme":"midnight","weather":{"lat":51.5074,"lon":-0.1278,"name":"London"},"pages":[)"
    R"({"id":"home","name":"Home",)" START_GRID R"(,"tiles":[)"
    R"({"id":"clock","type":"clock","style":"orbit","ring":"tick",)"
    POS(CELL(0, 0, 3, 2), CELL(0, 0, 2, 2), CELL(0, 0, 4, 2)) "},"
    R"({"id":"weather","type":"weather",)"
    POS(CELL(4, 0, 2, 2), CELL(2, 0, 2, 2), CELL(0, 2, 4, 2)) "},"
    R"({"id":"setup","type":"action","label":"Set up in a browser","sub":"touchdeck.local","icon":"mdi:cog",)"
    R"("color":"#F6C56B","tap":{"action":"none"},)"
    POS(CELL(0, 3, 2, 1), CELL(0, 3, 2, 1), CELL(0, 5, 2, 1)) "},"
    R"({"id":"toclocks","type":"action","label":"Clocks","icon":"mdi:chevron-right","color":"#B3A6FF",)"
    R"("tap":{"action":"page","page":"clocks"},)"
    POS(CELL(2, 3, 1, 1), CELL(2, 3, 1, 1), CELL(2, 5, 1, 1)) "},"
    R"({"id":"pchint","type":"action","label":"PC stats","sub":")" COMPANION R"(","icon":"mdi:console",)"
    R"("color":"#7DB5FF","when":"pc-off","tap":{"action":"none"},)"
    POS(CELL(4, 3, 2, 1), CELL(3, 3, 1, 1), CELL(3, 5, 1, 1)) "},"
    R"({"id":"pccpu","type":"metric","metric":1,"style":"chart","when":"pc-on",)"
    POS(CELL(4, 3, 2, 1), CELL(3, 3, 1, 1), CELL(3, 5, 1, 1)) "}]},"
    R"({"id":"clocks","name":"Clocks",)" START_GRID R"(,"tiles":[)"
    R"({"id":"blocks","type":"clock","style":"blocks",)"
    POS(CELL(0, 0, 3, 2), CELL(0, 0, 2, 2), CELL(0, 0, 4, 2)) "},"
    R"({"id":"breakout","type":"clock","style":"breakout",)"
    POS(CELL(3, 0, 3, 2), CELL(2, 0, 2, 2), CELL(0, 2, 4, 2)) "},"
    R"({"id":"tohome","type":"action","label":"Home","icon":"mdi:home","color":"#B3A6FF",)"
    R"("tap":{"action":"page","page":"home"},)"
    POS(CELL(0, 3, 1, 1), CELL(0, 3, 1, 1), CELL(0, 5, 1, 1)) "}]},"
    R"({"id":"pc","name":"PC","when":"pc-on",)"
    R"("layouts":{"landscape":{"cols":4,"rows":3},"portrait":{"cols":2,"rows":4}},"tiles":[)"
    R"({"id":"m1","type":"metric","metric":1,"style":"chart","pos":{"landscape":{"x":0,"y":0,"w":2}}},)"
    R"({"id":"m2","type":"metric","metric":2,"style":"chart","pos":{"landscape":{"x":2,"y":0,"w":2}}},)"
    R"({"id":"m3","type":"metric","metric":3},{"id":"m4","type":"metric","metric":4},)"
    R"({"id":"m5","type":"metric","metric":5},{"id":"m6","type":"metric","metric":6},)"
    R"({"id":"m7","type":"metric","metric":7,"style":"bar","pos":{"landscape":{"x":0,"y":2,"w":2}}},)"
    R"({"id":"m8","type":"metric","metric":8,"style":"bar","pos":{"landscape":{"x":2,"y":2,"w":2}}}]}]})";
#undef CELL
#undef POS
#undef START_GRID
#undef COMPANION

bool parseColor(const char* s, uint32_t& out) {
  if (!s || s[0] != '#' || strlen(s) != 7) return false;
  char* end = nullptr;
  const unsigned long v = strtoul(s + 1, &end, 16);
  if (!end || *end) return false;
  out = (uint32_t)v;
  return true;
}

bool parseHttp(JsonVariantConst v, TileAction& a, String* err, const String& where) {
  a.url = (const char*)(v["url"] | "");
  if (a.url.startsWith("https://")) {
    if (err) *err = where + ": https is not supported, use http on the LAN";
    return false;
  }
  if (!a.url.startsWith("http://") || a.url.length() < 8 || a.url.length() > 512) {
    if (err) *err = where + ": http needs an http:// url (max 512 characters)";
    return false;
  }
  for (JsonPairConst kv : v["headers"].as<JsonObjectConst>()) {
    const String name = kv.key().c_str();
    const String val = kv.value().as<const char*>() ? kv.value().as<const char*>() : "";
    if (!name.length() || name.indexOf(':') >= 0 || (name + val).indexOf('\n') >= 0 ||
        (name + val).indexOf('\r') >= 0) {
      if (err) *err = where + ": bad http header '" + name + "'";
      return false;
    }
    a.headers += name + ": " + val + "\n";
  }
  return true;
}

bool parseAction(JsonVariantConst v, TileAction& a, String* err, const String& where) {
  a = TileAction();
  if (v.isNull()) return true;
  const char* kind = v["action"] | "";
  if (!*kind) {
    a.kind = ACT_NONE;
  } else if (!strcmp(kind, "none")) {
    a.kind = ACT_NOTHING;
  } else if (!strcmp(kind, "toggle")) {
    a.kind = ACT_TOGGLE;
  } else if (!strcmp(kind, "more-info")) {
    a.kind = ACT_MORE_INFO;
  } else if (!strcmp(kind, "agent")) {
    a.kind = ACT_AGENT;
  } else if (!strcmp(kind, "screensaver")) {
    a.kind = ACT_SCREENSAVER;
  } else if (!strcmp(kind, "page")) {
    a.kind = ACT_PAGE;
    a.page = (const char*)(v["page"] | "");
    if (!a.page.length()) {
      if (err) *err = where + ": page action without a page id";
      return false;
    }
  } else if (!strcmp(kind, "http")) {
    a.kind = ACT_HTTP;
    if (!parseHttp(v, a, err, where)) return false;
    // A JSON body may be given as an object; it is sent as application/json.
    JsonVariantConst body = v["body"];
    if (body.is<const char*>()) a.body = (const char*)body;
    else if (!body.isNull()) {
      serializeJson(body, a.body);
      a.ctype = "application/json";
    }
    if (a.body.length() > 2048) {
      if (err) *err = where + ": http body too long (max 2048)";
      return false;
    }
    if (v["contentType"].is<const char*>()) a.ctype = (const char*)v["contentType"];
    if (!a.ctype.length() && a.body.length())
      a.ctype = a.body[0] == '{' || a.body[0] == '[' ? "application/json" : "text/plain";
    a.method = (const char*)(v["method"] | (a.body.length() ? "POST" : "GET"));
    a.method.toUpperCase();
    if (a.method != "GET" && a.method != "POST" && a.method != "PUT" && a.method != "PATCH" &&
        a.method != "DELETE") {
      if (err) *err = where + ": unknown http method '" + a.method + "'";
      return false;
    }
  } else if (!strcmp(kind, "pc")) {
    static const char* const kCmds[] = {"media_play_pause", "media_next", "media_prev", "media_stop",
                                        "volume_up", "volume_down", "volume_mute", "lock", "sleep",
                                        "restart", "shutdown", "hotkey"};
    a.kind = ACT_PC;
    a.pc = (const char*)(v["pc"] | "");
    a.cmd = (const char*)(v["cmd"] | "");
    bool known = false;
    for (const char* c : kCmds) known = known || a.cmd == c;
    if (!known) {
      if (err) *err = where + ": unknown PC command '" + a.cmd + "'";
      return false;
    }
    if (a.cmd == "hotkey") {
      // Sent as "hotkey:ctrl+shift+m"; the companion checks the key names.
      String keys = (const char*)(v["keys"] | "");
      keys.toLowerCase();
      bool ok = keys.length() > 0 && keys.length() <= 64;
      for (const char* k = keys.c_str(); *k; k++) ok = ok && (isalnum((unsigned char)*k) || *k == '+');
      if (!ok) {
        if (err) *err = where + ": hotkey keys must look like \"ctrl+shift+m\"";
        return false;
      }
      a.cmd += ":" + keys;
    }
  } else if (!strcmp(kind, "call-service")) {
    a.kind = ACT_CALL_SERVICE;
    a.domain = (const char*)(v["domain"] | "");
    a.service = (const char*)(v["service"] | "");
    if (!a.domain.length() || !a.service.length()) {
      if (err) *err = where + ": call-service needs domain and service";
      return false;
    }
    if (!v["data"].isNull()) serializeJson(v["data"], a.data);
  } else {
    if (err) *err = where + ": unknown action '" + kind + "'";
    return false;
  }
  return true;
}

// A number of cells in half cells (1.5 -> 3), rounded to the nearest half.
uint8_t halves(JsonVariantConst v, int def, int lo, int hi) {
  if (!v.is<float>()) return (uint8_t)def;
  return (uint8_t)constrain((int)lroundf(v.as<float>() * 2), lo, hi);
}

void parsePos(JsonVariantConst v, TilePos& p) {
  if (v.isNull()) return;
  p.set = v["x"].is<float>() && v["y"].is<float>();
  p.x = halves(v["x"], 0, 0, 30);
  p.y = halves(v["y"], 0, 0, 30);
  p.w = halves(v["w"], 2, 1, 2 * GRID_MAX);
  p.h = halves(v["h"], 2, 1, 2 * GRID_MAX);
}

void parseLevels(JsonVariantConst v, TileDef& t) {
  t.warn = v["warn"] | 0.0f;
  t.crit = v["crit"] | 0.0f;
  t.hasWarn = v["warn"].is<float>() && isfinite(t.warn);
  t.hasCrit = v["crit"].is<float>() && isfinite(t.crit);
}

bool parseEntityState(JsonVariantConst v, WhenDef& w) {
  const char* entity = v["entity"] | "";
  const char* state = v["state"] | "";
  if (!strchr(entity, '.') || state[0] == '\0' || !strcmp(state, "!")) return false;
  w.kind = WHEN_ENTITY;
  w.entity = entity;
  w.negate = state[0] == '!';
  w.state = state + (w.negate ? 1 : 0);
  return true;
}

bool parseWhen(JsonVariantConst v, WhenDef& w, String* err, const String& where) {
  if (v.isNull()) return true;
  if (v.is<const char*>()) {
    const char* s = v.as<const char*>();
    if (!strcmp(s, "pc-on")) w.kind = WHEN_PC_ON;
    else if (!strcmp(s, "pc-off")) w.kind = WHEN_PC_OFF;
    else if (!strcmp(s, "sound-on")) w.kind = WHEN_SOUND_ON;
    else if (!strcmp(s, "sound-off")) w.kind = WHEN_SOUND_OFF;
    else if (!strcmp(s, "music-on")) w.kind = WHEN_MUSIC_ON;
    else if (!strcmp(s, "music-off")) w.kind = WHEN_MUSIC_OFF;
    else if (!strcmp(s, "button")) w.kind = WHEN_BUTTON;
    else {
      if (err) *err = where + ": unknown when '" + s + "'";
      return false;
    }
    return true;
  }
  if (!v["printer"].isNull()) {
    const char* prn = v["printer"] | "";
    const char* st = v["state"] | "on";
    if (!prn[0] || (strcmp(st, "on") && strcmp(st, "printing"))) {
      if (err) *err = where + ": when needs a printer and state on or printing";
      return false;
    }
    w.kind = WHEN_PRINTER;
    w.printer = prn;
    w.printing = !strcmp(st, "printing");
    w.idleMin = (uint16_t)constrain((int)(v["idle"] | 0), 0, 1440);
    return true;
  }
  if (parseEntityState(v, w)) return true;
  if (err) *err = where + ": when needs an entity and a state";
  return false;
}

void parseGrid(JsonVariantConst v, uint8_t& cols, uint8_t& rows) {
  if (v.isNull()) return;
  cols = (uint8_t)constrain((int)(v["cols"] | cols), 1, GRID_MAX);
  rows = (uint8_t)constrain((int)(v["rows"] | rows), 1, GRID_MAX);
}

bool s_fsTried = false;
bool s_fsOk = false;

bool mountFs() {
  if (!s_fsTried) {
    s_fsTried = true;
    // The 16 MB table's "spiffs" partition has never been used on this
    // board, so formatting it on the first mount loses nothing.
    s_fsOk = LittleFS.begin(true, "/littlefs", 14, "spiffs");  // 8 held by icon fonts
    if (!s_fsOk) Serial.println("Deck: LittleFS mount FAILED");
  }
  return s_fsOk;
}

}  // namespace

// An unknown word counts as not set.
static IconMotion parseMotion(JsonVariantConst v) {
  const char* s = v | "";
  return !strcmp(s, "continuous") ? MOTION_CONTINUOUS : !strcmp(s, "once") ? MOTION_ONCE
       : !strcmp(s, "off") ? MOTION_OFF : MOTION_DEFAULT;
}

bool deckConfigParse(const char* json, size_t len, DeckConfig& out, String* err) {
  JsonDocument doc(psramJson());
  const DeserializationError de = deserializeJson(doc, json, len);
  if (de) {
    if (err) *err = String("JSON: ") + de.c_str();
    return false;
  }
  DeckConfig cfg;
  cfg.schema = doc["schema"] | 0;
  if (cfg.schema != 1) {
    if (err) *err = "unsupported schema (expected 1)";
    return false;
  }
  cfg.theme = (const char*)(doc["theme"] | "midnight");
  cfg.motion = parseMotion(doc["motion"]);
  cfg.largeIcon = constrain(doc["largeIcon"] | LARGE_ICON, LARGE_ICON_MIN, LARGE_ICON_MAX) & ~1;
  const char* names = doc["nameSize"] | "";
  cfg.nameSize = !strcmp(names, "small") ? NAME_SMALL : !strcmp(names, "medium") ? NAME_MEDIUM
               : !strcmp(names, "large") ? NAME_LARGE : NAME_AUTO;
  cfg.ledEntity = (const char*)(doc["led"]["entity"] | "");
  if (cfg.ledEntity.length() && !cfg.ledEntity.startsWith("input_boolean.") &&
      !cfg.ledEntity.startsWith("input_number.") && !cfg.ledEntity.startsWith("light.")) {
    if (err) *err = "led entity must be an input_boolean, input_number or light";
    return false;
  }
  cfg.weatherLat = doc["weather"]["lat"] | 0.0f;
  cfg.weatherLon = doc["weather"]["lon"] | 0.0f;
  if (!(fabsf(cfg.weatherLat) <= 90.0f) || !(fabsf(cfg.weatherLon) <= 180.0f)) {
    if (err) *err = "weather: lat must be -90..90 and lon -180..180";
    return false;
  }
  cfg.weatherImperial = !strcmp(doc["weather"]["units"] | "metric", "imperial");
  cfg.weatherName = (const char*)(doc["weather"]["name"] | "");
  JsonVariantConst wxEntity = doc["weather"]["entity"];
  cfg.weatherEntity = (const char*)(wxEntity | "");
  bool wxOk = wxEntity.isNull() || wxEntity.is<const char*>();
  if (wxOk && cfg.weatherEntity.length()) {
    wxOk = cfg.weatherEntity.startsWith("weather.") && cfg.weatherEntity.length() > 8 &&
           cfg.weatherEntity.length() < HA_RAW_ID;
    for (size_t i = 8; wxOk && i < cfg.weatherEntity.length(); i++) {
      const char ch = cfg.weatherEntity[i];
      wxOk = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
    }
  }
  if (!wxOk) {
    if (err) *err = "weather entity must be a weather.* entity";
    return false;
  }
  auto printerKnown = [&](const String& id) {
    for (const PrinterDef& d : cfg.printers)
      if (d.id == id) return true;
    return false;
  };
  for (JsonVariantConst pv : doc["printers"].as<JsonArrayConst>()) {
    PrinterDef d;
    d.id = (const char*)(pv["id"] | "");
    d.name = (const char*)(pv["name"] | "");
    d.ip = (const char*)(pv["ip"] | "");
    d.plug = (const char*)(pv["plug"] | "");
    d.energy = (const char*)(pv["energy"] | "");
    d.ha = !strcmp(pv["source"] | "lan", "ha");
    d.serial = (const char*)(pv["serial"] | "");
    // The id names NVS keys ("s_<id>"): short and plain.
    bool plain = d.id.length() >= 1 && d.id.length() <= 12;
    for (size_t i = 0; plain && i < d.id.length(); i++)
      plain = isalnum((unsigned char)d.id[i]) || d.id[i] == '_';
    if (!plain || printerKnown(d.id)) {
      if (err) *err = "printer id '" + d.id + "' must be unique, 1-12 letters, digits or _";
      return false;
    }
    if (d.ha ? !d.serial.length() : !d.ip.length()) {
      if (err) *err = "printer '" + d.id + "' needs " + (d.ha ? "a serial" : "an ip");
      return false;
    }
    if (d.plug.length() && !d.plug.startsWith("switch.") && !d.plug.startsWith("input_boolean.")) {
      if (err) *err = "printer '" + d.id + "' plug must be a switch or input_boolean";
      return false;
    }
    if (d.energy.length() && !d.energy.startsWith("sensor.")) {
      if (err) *err = "printer '" + d.id + "' energy must be a sensor";
      return false;
    }
    if (cfg.printers.size() >= MAX_PRINTERS) {
      if (err) *err = "too many printers (max " + String(MAX_PRINTERS) + ")";
      return false;
    }
    if (!d.name.length()) d.name = d.id;
    cfg.printers.push_back(d);
  }
  JsonArrayConst pages = doc["pages"].as<JsonArrayConst>();
  if (pages.isNull() || pages.size() == 0) {
    if (err) *err = "no pages";
    return false;
  }
  if (pages.size() > MAX_DECK_PAGES) {
    if (err) *err = "too many pages (max " + String(MAX_DECK_PAGES) + ")";
    return false;
  }
  for (JsonVariantConst pv : pages) {
    PageDef p;
    p.id = (const char*)(pv["id"] | "");
    p.name = (const char*)(pv["name"] | "");
    p.group = (const char*)(pv["group"] | "");
    const String oldPrinter = pv["printer"] | "";  // files up to 1.7.0: also hid the page with the printer off
    p.printer = (const char*)(pv["printerPage"] | "");
    if (!p.printer.length()) p.printer = oldPrinter;
    if (p.printer.length() && !printerKnown(p.printer)) {
      if (err) *err = "page '" + p.id + "': unknown printer '" + p.printer + "'";
      return false;
    }
    const char* type = pv["type"] | "tiles";
    if (!strcmp(type, "metrics")) continue;
    if (!p.id.length()) p.id = "page" + String(cfg.pages.size() + 1);
    if (!parseWhen(pv["when"], p.when, err, "page '" + p.id + "'")) return false;
    p.autoShow = p.when.kind != WHEN_ALWAYS && (pv["auto"] | false);
    if (oldPrinter.length() && p.when.kind == WHEN_ALWAYS) {
      p.when.kind = WHEN_PRINTER;
      p.when.printer = oldPrinter;
    }
    p.home = pv["home"] | false;
    parseGrid(pv["layouts"]["landscape"], p.cols[ORIENT_LANDSCAPE], p.rows[ORIENT_LANDSCAPE]);
    parseGrid(pv["layouts"]["portrait"], p.cols[ORIENT_PORTRAIT], p.rows[ORIENT_PORTRAIT]);
    JsonArrayConst frames = pv["frames"].as<JsonArrayConst>();
    if (frames.size() > MAX_PAGE_FRAMES) {
      if (err) *err = "page '" + p.id + "': too many frames (max " + String(MAX_PAGE_FRAMES) + ")";
      return false;
    }
    for (JsonVariantConst fv : frames) {
      FrameDef f;
      f.id = (const char*)(fv["id"] | "");
      if (!f.id.length()) {
        if (err) *err = "page '" + p.id + "': a frame needs an id";
        return false;
      }
      for (const FrameDef& o : p.frames)
        if (o.id == f.id) {
          if (err) *err = "page '" + p.id + "': frame id '" + f.id + "' used twice";
          return false;
        }
      f.hasBgColor = parseColor(fv["bgColor"] | (const char*)nullptr, f.bgColor);
      if (fv["opacity"].is<int>()) f.opacity = (int8_t)constrain(fv["opacity"].as<int>(), 0, 100);
      f.clear = fv["clear"] | false;
      const String div = fv["dividers"] | "";
      f.dividers = div == "short" ? FRAME_DIV_SHORT : div == "full" ? FRAME_DIV_FULL : FRAME_DIV_OFF;
      f.divWidth = (uint8_t)constrain(fv["dividerWidth"] | 1, 1, 3);
      const String axis = fv["dividerAxis"] | "";
      f.divAxis = axis == "cols" ? FRAME_AXIS_COLS : axis == "rows" ? FRAME_AXIS_ROWS : FRAME_AXIS_BOTH;
      f.outline = (uint8_t)constrain(fv["outline"] | 0, 0, 2);
      f.hasOutColor = parseColor(fv["outlineColor"] | (const char*)nullptr, f.outColor);
      if (fv["outlineOpacity"].is<int>()) f.outOpa = (int8_t)constrain(fv["outlineOpacity"].as<int>(), 0, 100);
      if (fv["dividerOpacity"].is<int>()) f.divOpa = (int8_t)constrain(fv["dividerOpacity"].as<int>(), 0, 100);
      f.hasDivColor = parseColor(fv["dividerColor"] | (const char*)nullptr, f.divColor);
      p.frames.push_back(f);
    }
    JsonArrayConst tiles = pv["tiles"].as<JsonArrayConst>();
    if (tiles.size() > MAX_PAGE_TILES) {
      if (err) *err = "page '" + p.id + "': too many tiles";
      return false;
    }
    for (JsonVariantConst tv : tiles) {
      TileDef t;
      t.id = (const char*)(tv["id"] | "");
      const String where = "page '" + p.id + "' tile '" + t.id + "'";
      const char* tt = tv["type"] | "action";
      if (!strcmp(tt, "toggle")) t.type = TILE_TOGGLE;
      else if (!strcmp(tt, "action")) t.type = TILE_ACTION;
      else if (!strcmp(tt, "sensor")) t.type = TILE_SENSOR;
      else if (!strcmp(tt, "slider")) t.type = TILE_SLIDER;
      else if (!strcmp(tt, "metric")) t.type = TILE_METRIC;
      else if (!strcmp(tt, "clock")) t.type = TILE_CLOCK;
      else if (!strcmp(tt, "media")) t.type = TILE_MEDIA;
      else if (!strcmp(tt, "viz")) t.type = TILE_VIZ;
      else if (!strcmp(tt, "agent")) t.type = TILE_AGENT;
      else if (!strcmp(tt, "printer")) t.type = TILE_PRINTER;
      else if (!strcmp(tt, "cover")) t.type = TILE_COVER;
      else if (!strcmp(tt, "weather")) t.type = TILE_WEATHER;
      else if (!strcmp(tt, "photo")) t.type = TILE_PHOTO;
      else {
        if (err) *err = where + ": unknown type '" + tt + "'";
        return false;
      }
      t.entity = (const char*)(tv["entity"] | "");
      t.label = (const char*)(tv["label"] | "");
      t.label.trim();
      t.noName = tv["label"].is<const char*>() && !t.label.length();
      t.sub = (const char*)(tv["sub"] | "");
      t.icon = (const char*)(tv["icon"] | "");
      if (t.type == TILE_COVER && !t.entity.startsWith("cover.")) {
        if (err) *err = where + ": a cover tile needs a cover entity";
        return false;
      }
      if (t.type == TILE_ACTION || t.type == TILE_TOGGLE || t.type == TILE_SLIDER || t.type == TILE_SENSOR ||
          t.type == TILE_COVER) {
        const char* style = tv["iconStyle"] | "";
        t.iconLarge = t.type != TILE_COVER && !strcmp(style, "large");
        t.iconPlain = t.iconLarge || !strcmp(style, "plain");
        t.nameCenter = t.type != TILE_SENSOR && t.type != TILE_COVER && !strcmp(style, "text");
        t.onIcon = (const char*)(tv["onIcon"] | "");
        t.lightIcon = tv["lightIcon"] | false;
      }
      if (t.type == TILE_METRIC) t.iconLarge = t.iconPlain = !strcmp(tv["iconStyle"] | "", "large");
      if (t.type == TILE_ACTION || t.type == TILE_TOGGLE || t.type == TILE_SLIDER || t.type == TILE_SENSOR ||
          t.type == TILE_COVER || t.type == TILE_AGENT || t.type == TILE_METRIC)
        t.anim = (const char*)(tv["anim"] | "");
      t.motion = parseMotion(tv["motion"]);
      t.iconAlwaysOn = !strcmp(tv["iconState"] | "", "on");
      parseEntityState(tv["iconState"], t.iconWhen);  // a half-filled one counts as none
      t.hasColor = parseColor(tv["color"] | (const char*)nullptr, t.color);
      t.hasTextColor = parseColor(tv["textColor"] | (const char*)nullptr, t.textColor);
      t.hasChartColor = parseColor(tv["chartColor"] | (const char*)nullptr, t.chartColor);
      t.hasBgColor = parseColor(tv["bgColor"] | (const char*)nullptr, t.bgColor);
      t.hasOnColor = parseColor(tv["onColor"] | (const char*)nullptr, t.onColor);
      t.hasOnTextColor = parseColor(tv["onTextColor"] | (const char*)nullptr, t.onTextColor);
      t.hasIconColor = parseColor(tv["iconColor"] | (const char*)nullptr, t.iconColor);
      t.hasOnIconColor = parseColor(tv["onIconColor"] | (const char*)nullptr, t.onIconColor);
      if (tv["opacity"].is<int>()) t.opacity = (int8_t)constrain(tv["opacity"].as<int>(), 0, 100);
      t.clear = tv["clear"] | false;
      if (tv["onOpacity"].is<int>()) t.onOpacity = (int8_t)constrain(tv["onOpacity"].as<int>(), 0, 100);
      if (tv["fillOpacity"].is<int>()) t.fillOpacity = (int8_t)constrain(tv["fillOpacity"].as<int>(), 0, 100);
      parsePos(tv["pos"]["landscape"], t.pos[ORIENT_LANDSCAPE]);
      parsePos(tv["pos"]["portrait"], t.pos[ORIENT_PORTRAIT]);
      if (!parseWhen(tv["when"], t.when, err, where)) return false;
      if (t.when.kind == WHEN_BUTTON) {
        if (err) *err = where + ": when 'button' is for pages";
        return false;
      }
      if (JsonVariantConst av = tv["attention"]; !av.isNull()) {
        const char* state = av["state"] | "";
        t.attention.negate = state[0] == '!';
        t.attention.state = state + (t.attention.negate ? 1 : 0);
        t.attention.minutes = (uint16_t)constrain((int)(av["min"] | 0), 0, 1440);
        if (!t.attention.state.length()) {
          if (err) *err = where + ": attention needs a state";
          return false;
        }
      }
      if (JsonObjectConst pv = tv["progress"]; !pv.isNull()) {
        t.progress.on = true;
        t.progress.entity = (const char*)(pv["entity"] | "");
        const float lo = pv["min"] | 0.0f, hi = pv["max"] | 100.0f;
        t.progress.hasRange = (!pv["min"].isNull() || !pv["max"].isNull()) && lo != hi;
        if (t.progress.hasRange) t.progress.min = lo, t.progress.max = hi;
      }
      t.hasRingColor = parseColor(tv["ringColor"] | (const char*)nullptr, t.ringColor);
      t.frame = (const char*)(tv["frame"] | "");
      if (t.type == TILE_METRIC) {
        const char* st = tv["style"] | "number";
        if (!strcmp(st, "rows")) {
          JsonVariantConst rows = tv["rows"], detail = tv["detail"];
          if (!rows.is<JsonArrayConst>() || rows.size() < 1 || rows.size() > MAX_SENSOR_ROWS ||
              (!detail.isNull() && (!detail.is<JsonArrayConst>() || detail.size() > 3))) {
            if (err) *err = where + ": rows must be 1.." + String(MAX_SENSOR_ROWS) + " metric ids, detail 0..3";
            return false;
          }
          for (int pass = 0; pass < 2; pass++)
            for (JsonVariantConst v : (pass ? detail : rows).as<JsonArrayConst>()) {
              const int id = v | 0;
              if (id < 1 || id > MAX_METRICS) {
                if (err) *err = where + ": metric id must be 1.." + String(MAX_METRICS);
                return false;
              }
              if (pass) t.detailMetrics.push_back((uint8_t)id);
              else t.rows.push_back({"", String(id), ""});
            }
        }
        const int m = tv["metric"] | (t.rows.empty() ? 0 : (int)t.rows[0].path.toInt());
        if (m < 1 || m > MAX_METRICS) {
          if (err) *err = where + ": metric id must be 1.." + String(MAX_METRICS);
          return false;
        }
        t.metric = (uint8_t)m;
        t.pc = (const char*)(tv["pc"] | "");
        t.style = !strcmp(st, "chart") ? METRIC_CHART : !strcmp(st, "bar") ? METRIC_BAR : METRIC_NUMBER;
        t.scaleMax = (uint16_t)constrain((int)(tv["scaleMax"] | 0), 0, 65535);
        parseLevels(tv, t);
        const JsonVariantConst at = tv["iconState"];
        for (const char* key : {"above", "below"})
          if (at[key].is<float>()) t.iconCmp = key[0] == 'a' ? 1 : -1, t.iconAt = at[key];
        p.tiles.push_back(t);
        continue;  // read-only: no tap or hold actions
      }
      if (t.type == TILE_SENSOR) {
        if (!tv["http"].isNull()) {
          TileAction source;
          if (!tv["http"].is<JsonObjectConst>() || !parseHttp(tv["http"], source, err, where + " http")) {
            if (err && !err->length()) *err = where + ": http must be an object";
            return false;
          }
          t.http.enabled = true;
          t.http.url = source.url;
          t.http.headers = source.headers;
          t.http.path = (const char*)(tv["http"]["path"] | "");
          t.http.poll = (uint16_t)constrain((int)(tv["http"]["poll"] | 30), 5, 3600);
          t.unit = (const char*)(tv["unit"] | "");
          t.detail = (const char*)(tv["detail"] | "");
          t.entity = "";
          JsonVariantConst rows = tv["rows"];
          if (!rows.isNull()) {
            if (!rows.is<JsonArrayConst>() || rows.size() < 1 || rows.size() > MAX_SENSOR_ROWS) {
              if (err) *err = where + ": rows must be an array of 1.." + String(MAX_SENSOR_ROWS);
              return false;
            }
            for (JsonVariantConst rv : rows.as<JsonArrayConst>()) {
              SensorRowDef row;
              row.label = (const char*)(rv["label"] | "");
              row.path = (const char*)(rv["path"] | "");
              row.value = (const char*)(rv["value"] | "");
              if (!row.path.length()) {
                if (err) *err = where + ": every row needs a path";
                return false;
              }
              t.rows.push_back(row);
            }
            t.scaleMax = (uint16_t)constrain((int)(tv["scaleMax"] | 0), 0, 65535);
          }
        }
        t.style = !strcmp(tv["style"] | "number", "chart") && t.rows.empty() ? METRIC_CHART : METRIC_NUMBER;
        t.duration = !strcmp(tv["format"] | "", "duration");
        if (tv["decimals"].is<int>()) t.decimals = (int8_t)constrain(tv["decimals"].as<int>(), 0, 3);
        t.hours = (uint8_t)constrain((int)(tv["hours"] | 24), 1, 168);
        parseLevels(tv, t);
        t.iconLevel = tv["iconLevel"] | false;
        t.iconFromHa = tv["iconFromHa"] | false;
        t.hasOkColor = parseColor(tv["okColor"] | (const char*)nullptr, t.okColor);
      }
      if (t.type == TILE_CLOCK || t.type == TILE_MEDIA || t.type == TILE_VIZ || t.type == TILE_WEATHER) {
        if (t.type == TILE_MEDIA) {
          t.pc = (const char*)(tv["pc"] | "");
          // entity = a Home Assistant player instead of a PC (#6).
          t.mediaAuto = t.entity.length() && (tv["auto"] | false);
          if (t.entity.length() && !t.entity.startsWith("media_player.")) {
            if (err) *err = where + ": now playing needs a media_player entity";
            return false;
          }
          // "bluos": the player's address for its queue, shuffle, repeat and love.
          t.bluos = (const char*)(tv["bluos"] | "");
          for (size_t c = 0; c < t.bluos.length(); c++) {
            const char ch = t.bluos[c];
            if (!isalnum((unsigned char)ch) && ch != '.' && ch != '-' && ch != ':') {
              if (err) *err = where + ": bluos must be a host or host:port";
              return false;
            }
          }
          if (!t.entity.length()) t.bluos = "";
          t.knobTracks = t.bluos.length() && !strcmp(tv["knob"] | "", "tracks");
        }
        if (t.type == TILE_VIZ) t.vizScope = !strcmp(tv["style"] | "bars", "scope");
        if (t.type == TILE_CLOCK) {
          t.clockDate = !strcmp(tv["date"] | "", "always");
          static const char* const kStyle[] = {"roll", "orbit", "blocks", "breakout", "rocks"};  // ClockStyle from 1
          const char* cs = tv["style"] | "";
          for (int k = 0; k < (int)(sizeof(kStyle) / sizeof(kStyle[0])); k++)
            if (!strcmp(cs, kStyle[k])) t.clockStyle = (uint8_t)(CLOCK_ROLL + k);
          t.clockTick = !strcmp(tv["ring"] | "", "tick");
          t.sun = tv["sun"] | false;
          t.moon = tv["moon"] | false;
        }
        if (t.type == TILE_WEATHER) {
          const char* fc = tv["forecast"] | "days";
          t.wxForecast = !strcmp(fc, "hours") ? 1 : !strcmp(fc, "none") ? 2 : 0;
          t.wxStill = !(tv["animate"] | true);
          const int days = tv["days"] | 0;
          t.wxDays = days >= 2 ? (uint8_t)std::min(days, 6) : 0;
          t.wxBack = (uint16_t)constrain(tv["flipBack"] | 0, 0, 3600);
          t.wxCycle = (uint16_t)constrain(tv["flipEvery"] | 0, 0, 3600);
          t.wxHiLo = !strcmp(tv["hiLo"] | "", "inline");
          const char* lay = tv["layout"] | "";
          t.wxLayout = !strcmp(lay, "rows") ? 1 : !strcmp(lay, "columns") ? 2 : 0;
          t.wxExtras = ((tv["feels"] | true) ? WX_FEELS : 0) | ((tv["humidity"] | true) ? WX_HUMIDITY : 0) |
                       ((tv["wind"] | true) ? WX_WIND : 0);
          t.sun = tv["sun"] | false;
          t.moon = tv["moon"] | false;
        }
        p.tiles.push_back(t);
        continue;
      }
      if (t.type == TILE_PHOTO) {
        t.entity = "";
        t.clear = true;  // the picture covers it: no glass to bake
        const String photo = tv["photo"] | "";
        if (wallValidName(photo)) t.photo = photo;
        static const char* const kSource[] = {"own", "daily", "both", "builtin"};
        const char* src = tv["source"] | "";
        for (uint8_t k = 0; k < 4; k++)
          if (!strcmp(src, kSource[k])) {
            t.photoSlides = true;
            t.photoSource = k;
          }
        t.photoEvery = (uint16_t)constrain(tv["every"] | 5, 1, 1440);
        t.photoShuffle = !strcmp(tv["order"] | "", "shuffle");
        // The focus belongs to the one picture; a gallery is cropped from the middle.
        if (!t.photoSlides) {
          t.focusX = (uint8_t)constrain(tv["focus"][0] | 50, 0, 100);
          t.focusY = (uint8_t)constrain(tv["focus"][1] | 50, 0, 100);
        }
        static const char* const kCaption[] = {"bottom-left", "bottom", "top-left", "top", "center"};  // CaptionPos
        const char* cap = tv["caption"] | "";
        for (uint8_t k = 0; k < 5; k++)
          if (!strcmp(cap, kCaption[k])) t.captionPos = (CaptionPos)k;
        const char* cs = tv["captionSize"] | "";
        t.captionSize = !strcmp(cs, "small") ? 0 : !strcmp(cs, "large") ? 2 : 1;
        for (JsonVariantConst v : tv["values"].as<JsonArrayConst>()) {
          String id = v | "";
          id.trim();
          if (id.indexOf('.') > 0 && t.readings.size() < MAX_PHOTO_READINGS) t.readings.push_back(id);
        }
      }
      if (t.type == TILE_PRINTER) {
        t.printer = (const char*)(tv["printer"] | "");
        if (!printerKnown(t.printer)) {
          if (err) *err = where + ": unknown printer '" + t.printer + "'";
          return false;
        }
        static const char* const kShow[] = {"hero", "nozzle", "bed", "chamber", "filament", "layer",
                                            "light", "ams", "slots", "summary", "fan", "ams_climate", "ring"};
        constexpr int nShow = sizeof(kShow) / sizeof(kShow[0]);
        const char* sh = tv["show"] | "hero";
        int k = 0;
        while (k < nShow && strcmp(sh, kShow[k])) k++;
        if (k == nShow) {
          if (err) *err = where + ": unknown show '" + sh + "'";
          return false;
        }
        t.show = (PrinterShow)k;
        const char* nz = tv["nozzle"] | "right";
        t.nozzle = !strcmp(nz, "left") ? 1 : !strcmp(nz, "auto") ? 2 : 0;
        t.amsUnit = constrain(tv["unit"] | 1, t.show == PS_AMS_CLIMATE ? 0 : 1, PRN_AMS_UNITS);
        static const char* const kFan[] = {"part", "aux", "chamber", "heatbreak", "exhaust", "aux_right"};
        const char* fan = tv["fan"] | "part";
        for (uint8_t f = 0; f < PRN_FANS; f++)
          if (!strcmp(fan, kFan[f])) t.fan = f;
        const char* view = tv["view"] | "humidity";
        t.amsView = !strcmp(view, "temp") ? AMS_VIEW_TEMP : !strcmp(view, "drying") ? AMS_VIEW_DRYING : AMS_VIEW_HUMIDITY;
        t.dryView = tv["drying"] | true;
        p.tiles.push_back(t);
        continue;  // built-in taps: light toggles, summary opens the printer page
      }
      if (t.type == TILE_SLIDER && !strcmp(tv["control"] | "", "pc-volume")) {
        t.pcVolume = true;
        t.pc = (const char*)(tv["pc"] | "");
        t.entity = "";
      }
      // Kept on other tiles' JSON (a type change in the portal) but not used.
      JsonVariantConst presets = tv["presets"];
      if (!presets.isNull() && (t.type == TILE_TOGGLE || t.type == TILE_SLIDER) && t.entity.startsWith("light.")) {
        if (!presets.is<JsonArrayConst>() || presets.size() > MAX_LIGHT_PRESETS) {
          if (err) *err = where + ": presets must be an array of up to " + String(MAX_LIGHT_PRESETS);
          return false;
        }
        for (JsonVariantConst pr : presets.as<JsonArrayConst>()) {
          LightPreset lp;
          const int k = pr["kelvin"] | 0;
          if (k) {
            if (k < 1000 || k > 20000) {
              if (err) *err = where + ": preset kelvin must be 1000..20000";
              return false;
            }
            lp.kelvin = (uint16_t)k;
          } else if (!parseColor(pr["color"] | (const char*)nullptr, lp.rgb)) {
            if (err) *err = where + ": a preset needs \"color\": \"#RRGGBB\" or \"kelvin\"";
            return false;
          }
          t.presets.push_back(lp);
        }
      }
      if (t.entity.startsWith("climate.")) {
        const char* temps = tv["temps"] | "target";
        if (!strcmp(temps, "target")) t.climateTemps = CLIMATE_TEMPS_TARGET;
        else if (!strcmp(temps, "current")) t.climateTemps = CLIMATE_TEMPS_CURRENT;
        else if (!strcmp(temps, "both")) t.climateTemps = CLIMATE_TEMPS_BOTH;
        else if (!strcmp(temps, "none")) t.climateTemps = CLIMATE_TEMPS_NONE;
        else if (!strcmp(temps, "stacked")) t.climateTemps = CLIMATE_TEMPS_STACKED;
        else {
          if (err) *err = where + ": temps must be target, current, both, stacked or none";
          return false;
        }
        JsonVariantConst modes = tv["modes"];
        if (!modes.isNull()) {
          if (!modes.is<JsonArrayConst>() || modes.size() > 8) {
            if (err) *err = where + ": modes must be an array of up to 8 HVAC modes";
            return false;
          }
          for (JsonVariantConst m : modes.as<JsonArrayConst>()) {
            const char* s = m | "";
            if (s[0] && std::find(t.hvacModes.begin(), t.hvacModes.end(), String(s)) == t.hvacModes.end())
              t.hvacModes.push_back(s);
          }
        }
      }

      JsonVariantConst clim = tv["climate"];
      if (!clim.isNull() && t.type == TILE_TOGGLE && t.entity.startsWith("climate.")) {
        if (!clim.is<JsonObjectConst>()) {
          if (err) *err = where + ": climate must be an object of true/false options";
          return false;
        }
        if (clim["big"] | false) t.climOpts |= CLIM_OPT_BIG;
        if (clim["tint"] | false) t.climOpts |= CLIM_OPT_TINT;
        if (clim["keys"] | false) t.climOpts |= CLIM_OPT_KEYS;
        if (clim["modes"] | false) t.climOpts |= CLIM_OPT_CHIPS;
        if (clim["modeIcons"] | false) t.climOpts |= CLIM_OPT_ICONS;
      }

      // A camera.* tile streams through Home Assistant; "camera" only says how often to look (#24).

      if (t.entity.startsWith("camera.")) {
        JsonVariantConst cam = tv["camera"];
        if (!cam.isNull()) {
          if (!cam.is<JsonObjectConst>()) {
            if (err) *err = where + ": camera must be an object";
            return false;
          }
          t.camera.fps = (uint8_t)constrain(cam["fps"] | 5, 1, 15);
          t.camera.snapSecs = (uint16_t)constrain(cam["snapSecs"] | 10, 0, 600);

        }
      }
      if (!parseAction(tv["tap"], t.tap, err, where + " tap")) return false;
      if (!parseAction(tv["hold"], t.hold, err, where + " hold")) return false;
      const char* cf = tv["confirm"] | "";
      if (!strcmp(cf, "off")) t.confirm = CONFIRM_OFF;
      else if (!strcmp(cf, "always")) t.confirm = CONFIRM_ALWAYS;
      else if (!strcmp(cf, "pin")) t.confirm = CONFIRM_PIN;
      else if (*cf) {
        if (err) *err = where + ": unknown confirm '" + cf + "'";
        return false;
      }
      // Defaults: a toggle toggles, anything holds to its detail card.
      // A thermostat opens its card: a stray tap would turn the heating off (#8).
      if (tv["tap"].isNull() && t.type == TILE_TOGGLE)
        t.tap.kind = t.entity.startsWith("climate.") ? ACT_MORE_INFO : ACT_TOGGLE;
      if (tv["tap"].isNull() && t.type == TILE_COVER) t.tap.kind = ACT_TOGGLE;
      // A slideshow's tap shows the next picture (ACT_NONE, see startAction).
      if (tv["tap"].isNull() && t.type == TILE_PHOTO && !t.photoSlides) t.tap.kind = ACT_NOTHING;
      // A picture has no state to toggle and no card.
      if (t.type == TILE_PHOTO)
        for (TileAction* a : {&t.tap, &t.hold})
          if (a->kind == ACT_TOGGLE || a->kind == ACT_MORE_INFO) a->kind = ACT_NOTHING;
      if (tv["tap"].isNull() && t.type == TILE_AGENT) t.tap.kind = ACT_AGENT;
      // A read-only sensor opens its card on a tap too.
      if (tv["tap"].isNull() && t.type == TILE_SENSOR && !t.http.enabled) t.tap.kind = ACT_MORE_INFO;
      // A camera has nothing to toggle: a tap opens its live card (#24).
      if (tv["tap"].isNull() && t.entity.startsWith("camera.")) t.tap.kind = ACT_MORE_INFO;
      // A slider toggles on a tap; a number has no on/off, so its card opens.
      if (tv["tap"].isNull() && t.type == TILE_SLIDER)
        t.tap.kind = t.entity.startsWith("input_number.") || t.entity.startsWith("number.")
                         ? ACT_MORE_INFO
                         : ACT_TOGGLE;
      // PC volume: a tap mutes; no HA card to hold for.
      if (t.pcVolume && tv["tap"].isNull()) {
        t.tap.kind = ACT_PC;
        t.tap.pc = t.pc;
        t.tap.cmd = "volume_mute";
      }
      // A button without an entity has no card worth holding for (#31).
      // Mirrors stateTile() in the portal.
      t.hideState = !strcmp(tv["stateText"] | "", "hide") && t.entity.length() && !t.entity.startsWith("climate.") &&
                    !t.sub.length() && !t.pcVolume && t.presets.empty() &&
                    (t.type == TILE_TOGGLE || t.type == TILE_SLIDER || t.type == TILE_COVER || t.type == TILE_ACTION);
      if (tv["hold"].isNull() && !t.http.enabled && !t.pcVolume && t.type != TILE_AGENT)
        t.hold.kind = (t.type == TILE_ACTION || t.type == TILE_PHOTO) && !t.entity.length() ? ACT_NOTHING : ACT_MORE_INFO;
      p.tiles.push_back(t);
    }
    cfg.pages.push_back(p);
  }
  if (cfg.pages.empty()) {
    if (err) *err = "no pages";
    return false;
  }
  out = cfg;
  return true;
}

bool deckActionParse(const char* json, size_t len, TileAction& out, String* err) {
  JsonDocument doc;
  const DeserializationError de = deserializeJson(doc, json, len);
  if (de) {
    if (err) *err = String("JSON: ") + de.c_str();
    return false;
  }
  return parseAction(doc.as<JsonVariantConst>(), out, err, "action");
}

bool deckFsReady() { return mountFs(); }

static bool wipeDirectory(const String& path, const char* keep) {
  std::vector<String> paths;
  File dir = LittleFS.open(path);
  if (!dir || !dir.isDirectory()) return false;
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) paths.push_back(f.path());
  dir.close();
  bool ok = true;
  for (const String& p : paths) {
    if (p == keep) continue;
    File f = LittleFS.open(p);
    const bool directory = f && f.isDirectory();
    f.close();
    if (directory) {
      ok &= wipeDirectory(p, keep);
      ok &= LittleFS.rmdir(p);
    } else ok &= LittleFS.remove(p);
  }
  return ok;
}

bool deckFsWipe(const char* keep) {
  return mountFs() && wipeDirectory("/", keep);
}

// The start page names the deck's own address.
static String defaultDeck() {
  String text = FPSTR(kDefaultDeck);
  text.replace("touchdeck.local", String(netSettings.hostname) + ".local");
  return text;
}

void deckConfigText(String& out) {
  if (mountFs() && LittleFS.exists(CONFIG_PATH)) {
    File f = LittleFS.open(CONFIG_PATH, "r");
    if (f) {
      f.setBufferSize(8192);  // over 4 KB: malloc puts it in PSRAM
      out = f.readString();
      f.close();
      // Stored files passed deckConfigParse already; only catch a damaged one.
      // A full parse here took ~14 KB of internal RAM in small Strings.
      JsonDocument doc(psramJson());
      if (!deserializeJson(doc, out) && doc["pages"].is<JsonArrayConst>()) return;
    }
  }
  out = defaultDeck();
}

bool deckConfigStore(const String& text, DeckConfig& out, String& err) {
  DeckConfig cfg;
  if (!deckConfigParse(text.c_str(), text.length(), cfg, &err)) return false;
  if (!mountFs()) {
    err = "storage not available";
    return false;
  }
  const char* tmp = "/deck.json.tmp";
  File f = LittleFS.open(tmp, "w");
  if (!f) {
    err = "cannot write the file";
    return false;
  }
  const size_t n = f.print(text);
  f.close();
  if (n != text.length()) {
    LittleFS.remove(tmp);
    err = "storage full";
    return false;
  }
  LittleFS.remove(CONFIG_PATH);
  if (!LittleFS.rename(tmp, CONFIG_PATH)) {
    err = "cannot replace the file";
    return false;
  }
  out = cfg;
  return true;
}

bool deckConfigLoad(DeckConfig& out, String* source, String* err) {
  if (err) *err = "";
  if (mountFs() && LittleFS.exists(CONFIG_PATH)) {
    File f = LittleFS.open(CONFIG_PATH, "r");
    if (f) {
      String text = f.readString();
      f.close();
      String why;
      if (deckConfigParse(text.c_str(), text.length(), out, &why)) {
        if (source) *source = CONFIG_PATH;
        return true;
      }
      if (err) *err = why;
      Serial.printf("Deck: %s rejected (%s), using the built-in deck\n", CONFIG_PATH, why.c_str());
    }
  }
  if (source) *source = "built-in";
  const String text = defaultDeck();
  return deckConfigParse(text.c_str(), text.length(), out, nullptr);
}

bool deckParseColor(const char* s, uint32_t& out) { return parseColor(s, out); }

}  // namespace deck
