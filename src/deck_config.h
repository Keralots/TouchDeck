// Guition deck configuration: `deck.json` schema v1 (see the deck plan).
//
// { "schema": 1, "theme": "midnight",
//   "pages": [
//     { "id": "desk", "name": "Desk",
//       "layouts": { "landscape": { "cols": 4, "rows": 3 } },
//       "tiles": [
//         { "id": "t1", "type": "toggle", "entity": "light.desk_lamp",
//           "label": "Desk lamp", "sub": null, "icon": "mdi:lightbulb",
//           "color": "#F6C56B",
//           "pos": { "landscape": { "x": 0, "y": 0, "w": 1, "h": 1 } },
//           "tap":  { "action": "toggle" },
//           "hold": { "action": "more-info" } } ] } ] }
//
// "led": { "entity": "input_number.desk_led" } (optional): the status LED's
// day level follows an input_boolean, input_number or light.
//
// A PC metric tile: { "type": "metric", "metric": <companion id>,
//   "pc": "<companion pc_id>" (optional, default the first known PC),
//   "style": "number" | "chart" | "bar", "scaleMax": 0 (= by unit) }.
// "pc": "@deck" shows the deck's own readings (ids in device_metrics.h).
// "style": "rows", "rows": [2, 3, 4, 5] (1..4 metric ids), "detail": [6, 7]
// (0..3 ids): label, bar and value per row, the detail values in a line under them.
//
// A sensor tile: { "type": "sensor", "entity": "sensor.temperature",
//   "style": "number" | "chart", "hours": 24 (1..168),
//   "warn": 25, "crit": 30 } (thresholds optional, in the sensor unit).
// crit < warn means lower is worse; otherwise higher is worse.
// "format": "duration" shows a number in s / min / h / d as "1h 49m".
// "decimals": 0..3 fixes the decimal places; absent = auto (#9).
//
// An HTTP sensor uses "http" instead of "entity":
// { "type": "sensor", "http": { "url": "http://host/usage",
//   "path": "cpu.used", "poll": 30, "headers": { "Name": "value" } },
//   "unit": "%", "style": "number" | "chart", "warn": 70, "crit": 90 }.
// GET only; poll = 5..3600 seconds (default 30). Dot paths accept array
// indexes; empty path reads a scalar body. Charts keep 48 numeric readings.
// HTTP sensors have no default tap/hold action or HA detail card.
// "detail": "runtime {ups.runtime_min|min}" adds a small line with
// values from the same reply; "|unit" formats a number as a duration.
// "rows": [{ "label": "5h", "path": "claude.five_hour.used" }, ...] (1..4)
// shows label, bar and value per row under the name instead of one reading;
// the bar spans 0..scaleMax (default 100) and goes when the tile is too narrow.
// A row "value": "{codex.five_hour.reset_min|min}" shows that text instead of
// the reading while the bar fits, else the reading. "{path}" fields also work
// in an HTTP sensor's "label" ("Codex {codex.five_hour.used}%").
// "icon": "none" on a button or sensor tile shows no icon.
//
// Bambu printers: "printers": [{ "id": "h2c", "name": "H2C",
//   "ip": "192.168.0.54", "plug": "switch.printer_plug" }] (plug optional:
//   its HA state powers the printer's connection and pages; serial and access
//   code live in NVS, never in deck.json). "source": "ha" with "serial" reads
//   the printer from Home Assistant's Bambu Lab integration instead (no ip,
//   no access code). "printerPage": "h2c" on a page makes it that
//   printer's page (follow, errors); "when" says when it shows. Older files have
//   "printer": "h2c" instead, read as both. A printer tile:
// { "type": "printer", "printer": "h2c", "show": "hero" | "nozzle" | "bed" |
//   "chamber" | "filament" | "layer" | "light" | "ams" | "slots" | "summary" |
//   "fan" | "ams_climate" | "ring", "nozzle": "left" | "right" | "auto", "unit": 1
//   (the 1-based AMS position; 0 = auto on ams_climate), "fan": "part" |
//   "aux" | "chamber" | "heatbreak" | "exhaust" | "aux_right",
//   "view": "humidity" | "temp" | "drying", "drying": false }.
//
// "type": "clock": the time, and the date when the tile has room
// (24h and time zone from the device settings). Read-only. "style": "roll"
// (digits roll in), "orbit" (a comet runs round the border once a minute;
// "ring": "tick" steps it each second, "chartColor" colours it) or "blocks"
// (block digits rebuilt dot by dot over a self-playing block strip, 2x1 and up),
// "breakout" (a ball knocks the changing digit apart) or "rocks" (an outline
// ship shoots it); both 2x1 and up.
//
// "type": "media": the PC's current track, cover and playback controls.
// { "type": "media", "pc": "<pc_id>" (optional), "color": "#7DB5FF" }.
// Takes "when" like other tiles; touches are built in, with no tap/hold actions.
//
// "type": "weather": now, and the next days or hours when the tile has room,
// from Open-Meteo (no key) or a Home Assistant weather entity.
// { "type": "weather", "forecast": "days" | "hours" |
//   "none", "animate": false, "color": "#4FA3FF" (rain chance), "days": 2..6,
//   "flipBack": s, "flipEvery": s, "hiLo": "inline", "layout": "rows" | "columns",
//   "feels": false, "humidity": false, "wind": false }.
// A tap flips days and hours. The place is one for the deck:
// "weather": { "lat": 52.23, "lon": 21.01, "name": "Warsaw",
//   "units": "metric" | "imperial", "entity": "weather.home" }; with "entity"
// the data comes from Home Assistant and the place only serves sun, moon and sky.
//
// "textColor": "#RRGGBB" (optional) colours the tile's text; for a metric
// tile "chartColor" colours the chart or bar line apart from "color" (the name).
// Tile look, all optional, else the theme: "bgColor" (background while off,
// the glass tint in Glass), "onColor" (fill while on, default "color"),
// "onTextColor", and in Glass "opacity" / "onOpacity" (0..100 %, else the
// display's Tile opacity / On opacity; auto text may still darken the glass).
// "clear": true (tiles and frames, Glass only) bakes no glass: the sharp picture
// shows under it, with a theme tint only where auto text would not read ("bgColor"
// and "opacity" unused).
// A cover tile takes "fillOpacity" (0..100 %) for its position shade; 0 hides it.
// Frames: a page's "frames": [{ "id": "f1", "bgColor", "opacity" }] and
// "frame": "f1" on tiles draw one card behind those tiles, which then lose
// their own background. Only while at least two of them are shown, touch each
// other and no other shown tile sits in their box; otherwise they stand alone.
// A frame's "dividers": "short" | "full" draws a hairline between its touching
// tiles ("dividerColor", else the theme text colour, faint; "dividerWidth" 1..3 px; "dividerOpacity" 0..100 %; "dividerAxis":
// "cols" | "rows" for one direction only). "outline": 1..2 px draws a line round
// the frame ("outlineColor", else the text colour; "outlineOpacity").
// Action, toggle, slider and sensor tiles take "iconStyle": "plain" (no
// circle, the icon fills its place), "iconColor" / "onIconColor" (else
// "color"; a plain icon while on: the text colour), "onIcon" (toggle) and
// "lightIcon": true (the light's own colour). "iconStyle": "large" (not cover)
// puts a big plain icon left of the name and the reading or state where the
// tile has room. "iconStyle": "text" (action, toggle, slider; saved with "icon":
// "none") centres the name in the largest font it fits, the state under it. A sensor also takes "iconLevel": true (the icon takes the
// warn / crit colour), "iconFromHa": true (the icon takes the entity's
// "icon_color" attribute while it has one) and "okColor" (the reading, and a
// level icon, while thresholds are set and none is reached).
//
// "presets": [{ "color": "#FF8800" }, { "kelvin": 2700 }] (1..4, toggle and
// slider tiles of a light, ignored elsewhere): round keys on the tile and its
// card that turn the light on in that colour or white shade.
//
// Climate tiles (#18): "temps": which temperatures follow the mode on the
// tile, "target" (default), "current", "both", "stacked" (both, the room's
// on a second line; a sensor tile shows it as both) or "none"; "modes": ["heat",
// "off"] limits and orders the HVAC mode chips on the card (absent = all).
//
// "type": "photo": one picture, or a slideshow when "source" is set.
// { "type": "photo", "photo": "0000001a.jpg" (uploaded in the portal),
//   "focus": [50, 30] (the part a crop keeps, %), "label": "Office" (the caption, none without it),
//   "caption": "bottom-left" | "bottom" | "top-left" | "top" | "center",
//   "captionSize": "small" | "medium" | "large",
//   "values": ["sensor.office_temperature"] (1..2 entities, their state in a line under the caption) }
// { "type": "photo", "source": "own" | "daily" | "both" | "builtin" (the wallpaper galleries),
//   "every": 5 (minutes, 1..1440), "order": "name" | "shuffle" }: a tap shows the next picture unless "tap" is set.
//
// "type": "slider": the tile is a level control (light brightness, cover
// position, fan speed, media volume, input_number / number); drag sideways to
// set it, tap toggles (numbers: opens the card).
// { "type": "slider", "control": "pc-volume", "pc": "<pc_id>" (optional) }:
// the PC's master volume through the companion; a tap mutes.
//
// "confirm": "off" | "always" | "pin" (optional): ask on the device before
// turning the tile off, or before any action it runs (tap and hold). "pin":
// nothing on the tile works without the PIN; like "always" while none is set.
//
// "when" (optional, any tile): the tile shows only while a condition holds
// and leaves its cell free otherwise, so two tiles can share a cell.
//   "pc-on" | "pc-off": the tile's PC (its "pc" command or metric PC, else
//     the first known one) is online / offline. Offline counts after a grace
//     period, so a companion restart does not reshuffle the page.
//   "sound-on" | "sound-off": a companion streams audio to the visualizer
//     (on after 2 s of sound, off after 30 s of silence).
//   { "entity": "switch.pc", "state": "on" }: the HA state equals "state";
//     "!on" = differs. Hidden until Home Assistant reports the entity.
//   { "printer": "h2c" | "*", "state": "on" | "printing", "idle": 30 }: the printer ("*" = any)
//     reports (powered and reachable) / has a job or had one in the last
//     "idle" minutes (0 = only during the job).
// A page takes "when" too (its PC is the first known one) and "auto": true:
// the deck slides to the page when it appears and back to the page shown
// before when it goes.
//
// "attention": { "state": "open", "min": 10 } (optional, tiles with an entity): the
// tile's edge glows every few seconds once the entity has been in that state for
// "min" minutes ("!open" = in any other state). No sound, a dark screen stays dark.
//
// "progress": { "entity": "sensor.dishwasher_progress", "min": 0, "max": 100 }
// (optional, tiles with an entity; {} = the tile's own entity, 0..100): a ring round
// the tile's edge shows how far the value is. No ring at "min" or without a value.
// "ringColor" colours it (also on a printer's "ring" tile), else the tile's colour.
//
// "motion": "continuous" | "once" | "off" (optional, on a tile with "anim" or for the
// whole deck beside "theme"): how much an animated icon moves. once = no loops, off =
// no movement. A tile without it follows the deck, a deck without it the board.
//
// "largeIcon": 32..56 (optional, beside "theme"): the size of "iconStyle": "large" icons
// in px, even, else 48. One size per deck: each takes a font slot. Tiles without a name
// fill themselves with their icon as before.
// "nameSize": "small" (14 px) | "medium" (17) | "large" (20 where it fits), beside it: the names on those
// tiles, else each takes the largest font it fits.
//
// "iconState": "on" (optional, on a tile with "anim"): the icon shows its active state
// all the time, except while the entity is unavailable. For an entity whose state says
// nothing about it, such as the time a dishwasher ends.
// "iconState": { "entity": "<entity_id>", "state": "Run" }: active while that entity is
// in the state ("!Run" = not in it), whatever the tile's own entity says. At rest while
// it is unavailable or unknown. Without an entity or a state it counts as not set.
//
// A metric tile takes "icon" or "anim" (small, before the name), "iconStyle": "large" (not
// rows: a big one left of the name, the number and a chart or bar), "iconColor", "warn" / "crit" in the
// metric's unit as sent (crit below warn = low is bad; without them the display's warning
// share counts, a battery warns when low) and "iconState": { "above": 60 } or { "below": 20 }.
// Without an icon state the icon plays larger changes, is active while the tile warns, and
// for a speed in RPM while it turns. On rows it follows the first one.
//
// "stateText": "hide" (optional; toggle, slider, cover, and action with an entity): no "On" or
// "62%" on the tile, the name takes the room; a tile about as wide as tall centres icon
// and name. "Unavailable" and a "sub" still show.
//
// An HTTP request as a tap or hold action (plain http on the LAN only):
// { "action": "http", "method": "POST", "url": "http://host/path",
//   "body": "text" | { json }, "contentType": "...", "headers": { "K": "v" } }.
// method defaults to GET, or POST with a body.
//
// A command to a PC running the companion (paired from the companion):
// { "action": "pc", "pc": "<pc_id>" (optional), "cmd": "media_play_pause" |
//   "media_next" | "media_prev" | "media_stop" | "volume_up" | "volume_down" |
//   "volume_mute" | "lock" | "sleep" | "restart" | "shutdown" | "hotkey" }.
// "hotkey" takes "keys": "ctrl+shift+m" (cmd then holds "hotkey:ctrl+shift+m").
//
// label / icon null = take them from Home Assistant later (Phase 3); until
// then the entity id stands in. `sub` is an optional fixed second line.
// Positions are keyed by orientation; a tile without one for the current
// orientation flows into the next free cell. Adjacent pages with the same
// "group" stack into one column: left/right moves between columns, up/down
// between the pages of a column. Pages of type "metrics" (left
// over from StatNode) are skipped.
#ifndef DECK_CONFIG_H
#define DECK_CONFIG_H

#include <Arduino.h>
#include <vector>
#include "board.h"

namespace deck {

constexpr int ORIENT_LANDSCAPE = 0;
constexpr int ORIENT_PORTRAIT = 1;
constexpr int MAX_DECK_PAGES = 8;
constexpr int MAX_PAGE_TILES = BOARD_MAX_PAGE_TILES;
// Cells per grid side; tiles sit and span in half cells.
constexpr int GRID_MAX = BOARD_GRID_MAX;

enum ClockStyle : uint8_t { CLOCK_CLASSIC = 0, CLOCK_ROLL, CLOCK_ORBIT, CLOCK_BLOCKS, CLOCK_BREAKOUT, CLOCK_ROCKS };
enum TileType : uint8_t { TILE_ACTION = 0, TILE_TOGGLE, TILE_SENSOR, TILE_METRIC, TILE_SLIDER, TILE_CLOCK, TILE_PRINTER, TILE_MEDIA, TILE_VIZ, TILE_COVER, TILE_WEATHER, TILE_AGENT, TILE_PHOTO };
enum CaptionPos : uint8_t { CAP_BOTTOM_LEFT = 0, CAP_BOTTOM, CAP_TOP_LEFT, CAP_TOP, CAP_CENTER };
enum PrinterShow : uint8_t { PS_HERO = 0, PS_NOZZLE, PS_BED, PS_CHAMBER, PS_FILAMENT, PS_LAYER, PS_LIGHT, PS_AMS, PS_SLOTS, PS_SUMMARY, PS_FAN, PS_AMS_CLIMATE, PS_RING };
enum AmsView : uint8_t { AMS_VIEW_HUMIDITY = 0, AMS_VIEW_TEMP, AMS_VIEW_DRYING };
constexpr int MAX_PRINTERS = 2;
enum IconMotion : uint8_t { MOTION_DEFAULT = 0, MOTION_CONTINUOUS, MOTION_ONCE, MOTION_OFF };
// Two looping icons take 14 points of a P4 core, on the S3 they fill it to 83 %.
#if CONFIG_IDF_TARGET_ESP32P4
constexpr IconMotion ICON_MOTION_BOARD = MOTION_CONTINUOUS;
#else
constexpr IconMotion ICON_MOTION_BOARD = MOTION_ONCE;
#endif
enum MetricStyle : uint8_t { METRIC_NUMBER = 0, METRIC_CHART, METRIC_BAR };
enum ActionKind : uint8_t {
  ACT_NONE = 0,
  ACT_TOGGLE,        // toggle the tile's entity
  ACT_CALL_SERVICE,  // {domain, service, data}
  ACT_PAGE,          // {page: id}
  ACT_MORE_INFO,     // detail popup
  ACT_HTTP,          // {method, url, body, contentType, headers}
  ACT_PC,            // {pc, cmd}: a command to a paired PC's companion
  ACT_NOTHING,       // "action": "none" set on purpose (ACT_NONE runs the entity's default)
  ACT_AGENT,         // start or end an AI agent conversation
  ACT_SCREENSAVER,   // sleep now as the Sleep card says (#23)
};
enum ClimateTemps : uint8_t {
  CLIMATE_TEMPS_TARGET = 0, CLIMATE_TEMPS_CURRENT, CLIMATE_TEMPS_BOTH, CLIMATE_TEMPS_NONE, CLIMATE_TEMPS_STACKED
};
// Climate tile "climate" options; tint, keys and chips need the big setpoint.
constexpr uint8_t CLIM_OPT_TINT = 1, CLIM_OPT_KEYS = 2, CLIM_OPT_CHIPS = 4, CLIM_OPT_ICONS = 8, CLIM_OPT_BIG = 16;
// Weather tile extras beside the temperature; "feels", "humidity", "wind": false turns one off.
constexpr uint8_t WX_FEELS = 1, WX_HUMIDITY = 2, WX_WIND = 4;
enum ConfirmMode : uint8_t { CONFIRM_NONE = 0, CONFIRM_OFF, CONFIRM_ALWAYS, CONFIRM_PIN };
enum WhenKind : uint8_t {
  WHEN_ALWAYS = 0, WHEN_PC_ON, WHEN_PC_OFF, WHEN_ENTITY, WHEN_SOUND_ON, WHEN_SOUND_OFF, WHEN_PRINTER,
  WHEN_MUSIC_ON, WHEN_MUSIC_OFF,
  WHEN_BUTTON,  // pages only: out of the swipes, shown while a Go to page action has it open
};

struct WhenDef {
  WhenKind kind = WHEN_ALWAYS;
  String entity, state;  // WHEN_ENTITY
  bool negate = false;   // "state": "!on"
  String printer;        // WHEN_PRINTER
  bool printing = false;  // WHEN_PRINTER: a job, not just reachable
  uint16_t idleMin = 0;   // WHEN_PRINTER printing: kept this long after the job
};

struct AttentionDef {
  String state;            // "" = off
  bool negate = false;     // "state": "!locked"
  uint16_t minutes = 0;
};

struct TileAction {
  ActionKind kind = ACT_NONE;
  String domain, service, data;  // data = service_data as JSON text
  String page;
  String method, url, body, ctype;  // ACT_HTTP
  String headers;                   // ACT_HTTP: "Name: value\n" lines
  String pc, cmd;                   // ACT_PC: companion pc_id ("" = first PC), command
};

// set = an explicit cell (x, y). w and h always apply: a tile with only a
// span flows into the next free place that fits it. All four in half cells
// (deck.json takes 0.5 steps: "w": 1.5).
struct TilePos {
  bool set = false;
  uint8_t x = 0, y = 0, w = 2, h = 2;
};

struct HttpSensorDef {
  bool enabled = false;
  String url, headers, path;
  uint16_t poll = 30;
};

// camera.* tile: how often to look at the stream (#24). The stream always comes from Home Assistant.
struct CameraDef {
  uint8_t fps = 5;         // live card frame cap, 1..15
  uint16_t snapSecs = 10;  // tile snapshot every N seconds, 0 = no picture on the tile

};

constexpr int MAX_SENSOR_ROWS = 4;
struct SensorRowDef {
  String label, path;
  String value;  // optional text template like "detail"; the bar keeps path
};

struct ProgressDef {
  bool on = false;
  String entity;  // "" = the tile's own
  bool hasRange = false;
  float min = 0, max = 100;
};

constexpr int MAX_LIGHT_PRESETS = 4;
constexpr size_t MAX_PHOTO_READINGS = 2;
struct LightPreset {
  uint32_t rgb = 0;     // 0xRRGGBB, used when kelvin is 0
  uint16_t kelvin = 0;  // a white shade
};

struct TileDef {
  String id;
  TileType type = TILE_ACTION;
  String entity, label, sub, icon;
  bool noName = false;  // "label": "" (or blank): show no name instead of HA's
  bool iconPlain = false;   // "iconStyle": "plain" or "large": no circle
  bool iconLarge = false;   // "iconStyle": "large"
  bool nameCenter = false;  // "iconStyle": "text": action, toggle, slider: no icon, the name centred
  bool iconLevel = false;   // sensor: the icon follows warn / crit
  bool iconFromHa = false;  // sensor: the icon takes the entity's "icon_color"
  bool hasOkColor = false;
  uint32_t okColor = 0;     // sensor "okColor"
  String onIcon;            // toggle: the icon while on, "" = icon
  String anim;              // "anim": Tweenicons icon id, animated in place of the MDI icon
  IconMotion motion = MOTION_DEFAULT;  // "motion": of the animated icon
  bool iconAlwaysOn = false;  // "iconState": "on"
  WhenDef iconWhen;           // "iconState": { entity, state }, else WHEN_ALWAYS
  int8_t iconCmp = 0;         // metric "iconState": 1 = "above", -1 = "below" iconAt
  float iconAt = 0;
  bool iconFixed() const { return iconAlwaysOn || iconCmp || iconWhen.kind == WHEN_ENTITY; }
  bool hideState = false;   // "stateText": "hide"
  bool lightIcon = false;   // "lightIcon": a light's icon takes its colour and brightness
  HttpSensorDef http;
  String unit;  // HTTP sensor: unit for JSON numbers only
  String detail;  // HTTP sensor: second line template, see above
  std::vector<SensorRowDef> rows;  // HTTP sensor: label + bar + value lines; metric: path = metric id
  std::vector<uint8_t> detailMetrics;  // metric rows: ids shown in the line under the rows
  bool duration = false;  // sensor: "format": "duration"
  int8_t decimals = -1;   // sensor: "decimals" 0..3, -1 = auto
  bool hasColor = false;
  uint32_t color = 0;
  bool hasTextColor = false, hasChartColor = false;
  uint32_t textColor = 0, chartColor = 0;
  bool hasBgColor = false, hasOnColor = false, hasOnTextColor = false;
  uint32_t bgColor = 0, onColor = 0, onTextColor = 0;
  bool hasIconColor = false, hasOnIconColor = false;
  uint32_t iconColor = 0, onIconColor = 0;
  int8_t opacity = -1, onOpacity = -1;  // Glass, %, -1 = the display setting
  bool clear = false;                   // Glass: no glass of its own
  int8_t fillOpacity = -1;              // TILE_COVER shade, %, -1 = the theme default
  TilePos pos[2];
  TileAction tap, hold;
  ConfirmMode confirm = CONFIRM_NONE;
  uint8_t metric = 0;  // TILE_METRIC: companion metric id
  String pc;           // PC metric, media and volume: companion pc_id, "" = the first known PC
  MetricStyle style = METRIC_NUMBER;
  uint8_t hours = 24;  // TILE_SENSOR: history period, 1..168 hours
  bool hasWarn = false, hasCrit = false;
  float warn = 0, crit = 0;
  uint16_t scaleMax = 0;  // 0 = full scale by unit (sensor rows: 100)
  String printer;         // TILE_PRINTER: printer id
  PrinterShow show = PS_HERO;
  uint8_t nozzle = 0;     // PS_NOZZLE: 0 = right / only, 1 = left, 2 = the active one
  uint8_t amsUnit = 1;    // PS_AMS, PS_AMS_CLIMATE: 1-based position in the reported units, 0 = auto
  uint8_t fan = 0;        // PS_FAN: PrinterFan
  AmsView amsView = AMS_VIEW_HUMIDITY;  // PS_AMS_CLIMATE
  bool dryView = true;    // PS_AMS_CLIMATE: the drying view while the unit dries
  bool pcVolume = false;  // TILE_SLIDER: "control": "pc-volume"
  bool mediaAuto = false;  // TILE_MEDIA: "auto": the PC or the HA player, whichever plays
  String bluos;            // TILE_MEDIA: BluOS player host for queue, shuffle, repeat, love
  bool knobTracks = false;  // TILE_MEDIA "knob": "tracks": a knob on it browses the queue
  bool vizScope = false;   // TILE_VIZ: "style": "scope" (waveform) instead of bars
  bool clockDate = false;  // TILE_CLOCK: "date": "always" (default: only when it fits)
  uint8_t clockStyle = 0;  // TILE_CLOCK: CLOCK_*
  bool clockTick = false;  // TILE_CLOCK orbit: "ring": "tick"
  uint8_t wxForecast = 0;  // TILE_WEATHER: "forecast": 0 days, 1 hours, 2 none
  bool wxStill = false;    // TILE_WEATHER: "animate": false (icons at rest)
  uint8_t wxDays = 0;      // TILE_WEATHER: "days": 2..6 forecast days, 0 = as many as fit
  uint16_t wxBack = 0;     // TILE_WEATHER: "flipBack": s after a tap until its own view is back, 0 = stays
  uint16_t wxCycle = 0;    // TILE_WEATHER: "flipEvery": s between days and hours, 0 = on a tap only
  bool wxHiLo = false;     // TILE_WEATHER: "hiLo": "inline": a day's high and low on one line in columns
  uint8_t wxLayout = 0;    // TILE_WEATHER: "layout": 0 auto, 1 "rows", 2 "columns" for the forecast
  uint8_t wxExtras = WX_FEELS | WX_HUMIDITY | WX_WIND;  // TILE_WEATHER: WX_* shown where there is room
  bool sun = false;        // TILE_CLOCK, TILE_WEATHER: "sun": true, sunrise and sunset where there is room
  bool moon = false;       // TILE_CLOCK, TILE_WEATHER: "moon": true, the moon's phase where there is room
  bool photoSlides = false;   // TILE_PHOTO: "source" set: a slideshow, else the one picture
  String photo;               // TILE_PHOTO: "photo": a file of the tile pictures
  uint8_t photoSource = 0;    // TILE_PHOTO slideshow: 0 own, 1 daily, 2 both, 3 built-in
  uint16_t photoEvery = 5;    // TILE_PHOTO slideshow: minutes
  bool photoShuffle = false;  // TILE_PHOTO slideshow: "order": "shuffle"
  uint8_t focusX = 50, focusY = 50;  // TILE_PHOTO: "focus", %
  CaptionPos captionPos = CAP_BOTTOM_LEFT;  // TILE_PHOTO: "caption"
  uint8_t captionSize = 1;    // TILE_PHOTO: "captionSize": 0 small, 1 medium, 2 large
  std::vector<String> readings;  // TILE_PHOTO: "values": entities whose state stands under the caption
  std::vector<LightPreset> presets;  // toggle / slider light tiles
  uint8_t climateTemps = 0;          // climate: CLIMATE_TEMPS_*
  std::vector<String> hvacModes;     // climate: "modes", empty = what the entity offers
  uint8_t climOpts = 0;              // climate: CLIM_OPT_* from "climate", all off by default
  CameraDef camera;                  // camera.*: live card and tile snapshots (#24)
  WhenDef when;
  AttentionDef attention;
  ProgressDef progress;
  bool hasRingColor = false;
  uint32_t ringColor = 0;
  String frame;  // "frame": the id of a frame on its page
  bool shown = true;  // runtime: "when" as the pages were last built
};

constexpr int MAX_PAGE_FRAMES = 8;
struct FrameDef {
  String id;
  bool hasBgColor = false;
  uint32_t bgColor = 0;
  int8_t opacity = -1;  // Glass, %, -1 = the display setting
  bool clear = false;   // Glass: no glass
  uint8_t dividers = 0;  // FRAME_DIV_*
  uint8_t divWidth = 1;  // px, 1..3
  int8_t divOpa = -1;    // %, -1 = 15 with the auto colour, else 100
  uint8_t divAxis = 0;   // FRAME_AXIS_*
  uint8_t outline = 0;   // px, 0 = none
  bool hasOutColor = false;
  uint32_t outColor = 0;
  int8_t outOpa = -1;    // %, -1 = 25 with the auto colour, else 100
  bool hasDivColor = false;
  uint32_t divColor = 0;
};
enum : uint8_t { FRAME_DIV_OFF, FRAME_DIV_SHORT, FRAME_DIV_FULL };
enum : uint8_t { FRAME_AXIS_BOTH, FRAME_AXIS_COLS, FRAME_AXIS_ROWS };

struct PrinterDef {
  String id, name, ip;
  String plug;  // HA switch that powers the printer, "" = always powered
  String energy;  // HA energy meter (kWh / Wh total) for the energy of a print, optional
  bool ha = false;  // "source": "ha": state from the Bambu Lab integration in HA
  String serial;    // HA source: the printer's serial number
};

struct PageDef {
  String id, name;
  String group;  // adjacent pages with the same group form one column
  String printer;  // "printerPage": the printer this page belongs to, "" = none
  WhenDef when;
  bool autoShow = false;  // "auto": slide here when it appears, back when it goes
  bool home = false;      // "home": the page the deck starts on
  bool shown = true;      // runtime, as for tiles
  uint8_t cols[2] = {BOARD_GRID_LANDSCAPE_COLS, BOARD_GRID_PORTRAIT_COLS};
  uint8_t rows[2] = {BOARD_GRID_LANDSCAPE_ROWS, BOARD_GRID_PORTRAIT_ROWS};
  std::vector<TileDef> tiles;
  std::vector<FrameDef> frames;
};

enum NameSize : uint8_t { NAME_AUTO, NAME_SMALL, NAME_MEDIUM, NAME_LARGE };
constexpr int LARGE_ICON = 48, LARGE_ICON_MIN = 32, LARGE_ICON_MAX = 56;  // px

struct DeckConfig {
  uint8_t schema = 1;
  uint8_t largeIcon = LARGE_ICON;  // "largeIcon": "iconStyle": "large" tiles, px
  NameSize nameSize = NAME_AUTO;   // "nameSize": the names on those tiles
  IconMotion motion = MOTION_DEFAULT;  // "motion": of icons whose tile has none
  String theme;
  String ledEntity;  // HA entity the LED's day level follows, empty = none
  float weatherLat = 0, weatherLon = 0;  // "weather": the place of the weather tiles, 0,0 = not set
  bool weatherImperial = false;
  String weatherName;  // shown on big weather tiles without a label of their own
  String weatherEntity;  // HA weather.* entity, empty = Open-Meteo
  std::vector<PrinterDef> printers;
  std::vector<PageDef> pages;
};

// Mounts LittleFS (the board's spare data partition) on first use. Loads
// /deck.json when present and valid, otherwise the built-in default. Fills
// *source with where the config came from and *err with why a stored file
// was rejected (empty when it was not).
bool deckConfigLoad(DeckConfig& out, String* source, String* err);
// Parse and validate a JSON document. Used by the loader and, later, by the
// portal before anything is written.
bool deckConfigParse(const char* json, size_t len, DeckConfig& out, String* err);
// "#RRGGBB" -> 0xRRGGBB.
bool deckParseColor(const char* s, uint32_t& out);
// One tap/hold action object on its own (the portal's HTTP Test button).
bool deckActionParse(const char* json, size_t len, TileAction& out, String* err);
// The stored /deck.json text, or the built-in default.
void deckConfigText(String& out);
// Validate and store as /deck.json (written to a temp file, then renamed, so a
// power cut never leaves half a file). On success *out is the parsed config.
bool deckConfigStore(const String& text, DeckConfig& out, String& err);
// LittleFS mounted (mounts on first call).
bool deckFsReady();
// Factory reset: delete every stored file but keep (a path such as "/mdi.ttf").
bool deckFsWipe(const char* keep);

}  // namespace deck

#endif  // DECK_CONFIG_H
