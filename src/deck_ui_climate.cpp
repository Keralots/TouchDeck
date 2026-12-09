// Deck UI: climate tiles with "big" on: the setpoint as a hero number, a mode / room
// temperature / humidity line, and per TileDef::climOpts a mode tint, - / + keys and
// mode chips. Small tiles keep the plain button; a tap on the body opens the card (#8).
#include "deck_ui_int.h"

namespace deckui {

bool isClimateTile(const TileRt& r) {
  return r.def->type == TILE_TOGGLE && (r.def->climOpts & CLIM_OPT_BIG) && r.def->entity.startsWith("climate.");
}

static bool climAvail(const HaEntity& e) {
  return e.known && e.state != "unavailable" && e.state != "unknown";
}

// The action tints, from this repo's palette: the encoder's climate accents
// (deck_ui_encoder.cpp) and the fan / switch green. Idle and off keep the
// tile's own background.
constexpr uint32_t CLIM_WARM = 0xFFB45C;   // heating
constexpr uint32_t CLIM_COOL = 0x66B9FF;   // cooling
constexpr uint32_t CLIM_GREEN = 0x5CC9A7;  // drying, fan

static uint32_t climateTint(const HaEntity& e) {
  if (!climAvail(e) || e.state == "off") return 0;
  // The MODE tints, not the action: a heating thermostat sits idle at its setpoint
  // much of the day, and an untinted tile then reads as though nothing is on.
  const String& m = e.state;
  if (m == "heat" || m == "preheating") return CLIM_WARM;
  if (m == "cool" || m == "dry") return CLIM_COOL;
  if (m == "auto" || m == "fan_only" || m == "heat_cool") return CLIM_GREEN;
  return 0;
}

// The tint is a local background over the tile's own colours, which are put
// back when it goes away (makeTile set them as local styles too). Text on a tint
// is white; otherwise the labels inherit the tile's own text colour.
static void climateSetTint(TileRt& r, uint32_t tint) {
  if (tint) {
    lv_obj_set_style_bg_color(r.obj, lv_color_hex(tint), 0);
    lv_obj_set_style_bg_color(r.obj, lv_color_hex(tint), LV_STATE_CHECKED);
  } else {
    lv_obj_set_style_bg_color(r.obj, lv_color_hex(tileBg(*r.def)), 0);
    lv_obj_set_style_bg_color(r.obj, lv_color_hex(tileOnFill(*r.def)), LV_STATE_CHECKED);
  }
  lv_obj_t* labels[] = {r.name, r.sub, r.climHero, r.climDeg, r.climSec[0], r.climSec[1], r.climSec[2], r.climSec[3]};
  for (lv_obj_t* l : labels) {
    if (!l) continue;
    if (tint) lv_obj_set_style_text_color(l, lv_color_white(), 0);
    else lv_obj_remove_local_style_prop(l, LV_STYLE_TEXT_COLOR, 0);
  }
}

// --- The tile's pending setpoint or mode -------------------------------------------------
// One slot, mirroring the card's s_climWant / s_climModeWant debounce: taps move the
// asked value at once and one set_temperature goes out when they stop (CLIM_SEND_MS);
// it settles back to what Home Assistant reports after CLIM_SETTLE_MS without a
// confirmation. A mode chip sends its set_hvac_mode right away, like the card does.
constexpr uint32_t CLIM_SEND_MS = 700, CLIM_SETTLE_MS = 5000;

struct ClimWant {
  int tile = -1;
  String entity;                // the asked setpoint's entity, for a flush without its tile
  float low = NAN, high = NAN;  // the asked setpoint; high: heat/cool range only
  bool sent = false;            // the call went out, waiting for HA to report it
  lv_timer_t* timer = nullptr;
  String mode;                  // an asked hvac_mode, wanted-then-settle like the card's
  uint32_t modeMs = 0;
  lv_timer_t* modeTimer = nullptr;  // redraws once the asked mode's settle ends
};
static ClimWant s_climTile;

static void climateTileWantClear() {
  if (s_climTile.timer) lv_timer_delete(s_climTile.timer);
  if (s_climTile.modeTimer) lv_timer_delete(s_climTile.modeTimer);
  s_climTile = {};
}

// An asked setpoint not sent yet goes out before its slot is reused or its tile rebuilt.
void climateTileFlush() {
  if (!s_climTile.sent && isfinite(s_climTile.low) && s_climTile.entity.length())
    climateSendTemperature(s_climTile.entity, s_climTile.low, s_climTile.high);
  climateTileWantClear();
}

// A temperature per its step: whole when the step is a full degree or the value is
// integral, one decimal otherwise  -  never "70.0". The hero, the asked value and the
// indoor reading all go through here; pass step 0 for readings no step governs.
static void climTempText(float v, float step, char* out, size_t n) {
  if (step >= 1 || fabsf(v - roundf(v)) < 0.05f) snprintf(out, n, "%.0f", v);
  else snprintf(out, n, "%.1f", v);
}

// The chips' modes: the card's list, so the tile's "modes" filter and order apply.
static int climModes(const TileRt& r, const HaEntity& e, String* out, int max) {
  int n = 0;
  for (const String& m : climateModeList(*r.def, e))
    if (n < max) out[n++] = m;
  return n;
}

static void climateRender(TileRt& r, const HaEntity* given = nullptr);

static void onClimTileTimer(lv_timer_t*) {
  s_climTile.timer = nullptr;  // one-shot: it deletes itself
  if (s_climTile.tile < 0 || s_climTile.tile >= (int)s_tiles.size()) {
    climateTileWantClear();
    return;
  }
  TileRt& r = s_tiles[s_climTile.tile];
  if (!isClimateTile(r)) {
    climateTileWantClear();
    return;
  }
  HaEntity e;
  const bool ok = haGetEntity(r.def->entity, e) && climAvail(e) && isfinite(s_climTile.low);
  if (!ok || s_climTile.sent)
    climateTileWantClear();  // gone, or Home Assistant never reported it: show what it has
  else if (climateSendTemperature(r.def->entity, s_climTile.low, s_climTile.high)) {
    s_climTile.sent = true;
    s_climTile.timer = lv_timer_create(onClimTileTimer, CLIM_SETTLE_MS, nullptr);
    lv_timer_set_repeat_count(s_climTile.timer, 1);
  } else
    climateTileWantClear();  // refused: show what HA has (the toast came with it)
  climateRender(r);
}

static void climateNudge(TileRt& r, int dir) {
  HaEntity e;
  if (!haGetEntity(r.def->entity, e) || !climateHasSetpoint(e)) return;
  const int idx = (int)(&r - s_tiles.data());
  const int prev = s_climTile.tile;  // one slot: another tile's asked value is dropped
  if (prev != idx) {
    climateTileFlush();
    if (prev >= 0 && prev < (int)s_tiles.size()) climateRender(s_tiles[prev]);
  }
  float low = s_climTile.low, high = s_climTile.high;  // asked-or-real: NAN falls back to the entity's own
  if (!climateAdjust(e, dir, low, high)) return;       // already at its min / max
  s_climTile.tile = idx;
  s_climTile.entity = r.def->entity;
  s_climTile.low = low;
  s_climTile.high = high;
  s_climTile.sent = false;
  if (s_climTile.timer) lv_timer_delete(s_climTile.timer);  // five taps are one set_temperature
  s_climTile.timer = lv_timer_create(onClimTileTimer, CLIM_SEND_MS, nullptr);
  lv_timer_set_repeat_count(s_climTile.timer, 1);
  climateRender(r);  // the asked value shows at once
}

// A mode chip: the same call shape and optimistic wanted-then-settle as the card's
// onClimateMode. An asked setpoint is dropped  -  a mode change may move it (the card
// clears its own for the same reason).
static void climateModeSet(TileRt& r, const String& mode) {
  // Another tile's asked setpoint goes out before this mode, and that tile shows HA's state again.
  const int idx = (int)(&r - s_tiles.data()), prev = s_climTile.tile;
  if (prev != idx) {
    climateTileFlush();
    if (prev >= 0 && prev < (int)s_tiles.size()) climateRender(s_tiles[prev]);
  }
  if (!haCallService("climate", "set_hvac_mode", r.def->entity, "{\"hvac_mode\":\"" + mode + "\"}")) {
    climateCallFailed();
    return;
  }
  if (s_climTile.timer) {
    lv_timer_delete(s_climTile.timer);
    s_climTile.timer = nullptr;
  }
  s_climTile.low = s_climTile.high = NAN;
  s_climTile.sent = false;
  s_climTile.tile = idx;
  s_climTile.mode = mode;
  s_climTile.modeMs = millis();
  // HA may refuse without a state change: redraw when the settle ends anyway.
  if (s_climTile.modeTimer) lv_timer_delete(s_climTile.modeTimer);
  s_climTile.modeTimer = lv_timer_create(
      [](lv_timer_t*) {
        s_climTile.modeTimer = nullptr;
        if (s_climTile.tile >= 0 && s_climTile.tile < (int)s_tiles.size()) climateRender(s_tiles[s_climTile.tile]);
      },
      CLIM_SETTLE_MS + 50, nullptr);
  lv_timer_set_repeat_count(s_climTile.modeTimer, 1);
  climateRender(r);
}

// A mode chip asks first when the tile's "confirm" wants it - off counts as a turn-off (#21),
// exactly like the card's mode buttons and the cover buttons do.
static void climateChipPress(TileRt& r, const String& mode) {
  if (confirmWanted(*r.def, mode == "off")) {
    openConfirmFor((int)(&r - &s_tiles[0]),
                   mode == "off" ? String(tx(L_DO_TURN_OFF)) : climateWord(mode),
                   [mode](TileRt& t) { climateModeSet(t, mode); });
    return;
  }
  climateModeSet(r, mode);
}

void climateEvent(lv_event_t* e) {
  const size_t tag = (size_t)(uintptr_t)lv_event_get_user_data(e), idx = tag / 2;
  if (idx >= s_tiles.size()) return;
  hapticTap();
  audioClick();
  const int dir = tag % 2 ? 1 : -1;
  tileGuard(s_tiles[idx], [dir](TileRt& r) { climateNudge(r, dir); });
}

static void climateChipEvent(lv_event_t* e) {
  const size_t tag = (size_t)(uintptr_t)lv_event_get_user_data(e), idx = tag / CLIM_MAX_MODES;
  if (idx >= s_tiles.size()) return;
  hapticTap();
  audioClick();
  TileRt& r = s_tiles[idx];
  HaEntity en;
  if (!haGetEntity(r.def->entity, en)) return;
  String modes[CLIM_MAX_MODES];
  const int n = climModes(r, en, modes, CLIM_MAX_MODES);
  const size_t i = tag % CLIM_MAX_MODES;
  if ((int)i >= n) return;
  String mode = modes[i];
  tileGuard(r, [mode](TileRt& t) { climateChipPress(t, mode); });
}

// --- Building and laying out -------------------------------------------------------------

// The pads (coverButton's look, EVENT_BUBBLE cleared so a pad tap never opens the
// card), the hero number with its degree sign and the secondary line's parts, then up
// to CLIM_MAX_MODES chips for the hvac modes; all hidden until climateRender lays them out.
void makeClimateButtons(TileRt& r, size_t idx) {
  const uint32_t accent = tileAccent(*r.def);
  for (int i = 0; i < 2; i++) {
    lv_obj_t* b = r.climBtns[i] = coverButton(r.obj, accent);
    lv_obj_t* l = lv_obj_get_child(b, 0);
    setFont(l, &deck_font_20);
    lv_label_set_text(l, i ? LV_SYMBOL_PLUS : LV_SYMBOL_MINUS);
    lv_obj_add_event_cb(b, climateEvent, LV_EVENT_SHORT_CLICKED, (void*)(uintptr_t)(idx * 2 + i));
    showObj(b, false);
  }
  r.climHero = lv_label_create(r.obj);
  lv_obj_remove_flag(r.climHero, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  showObj(r.climHero, false);
  r.climDeg = lv_label_create(r.obj);
  lv_obj_remove_flag(r.climDeg, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  showObj(r.climDeg, false);
  // The secondary line's parts: thermometer glyph, indoor temp, droplet glyph, humidity.
  for (int i = 0; i < 4; i++) {
    lv_obj_t* l = r.climSec[i] = lv_label_create(r.obj);
    lv_obj_remove_flag(l, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_set_style_text_opa(l, LV_OPA_70, 0);  // like the tile's own sub line
    showObj(l, false);
  }
  for (int i = 0; i < CLIM_MAX_MODES; i++) {
    lv_obj_t* b = r.climModeBtns[i] = coverButton(r.obj, accent);
    setFont(lv_obj_get_child(b, 0), &deck_font_14);
    // The active mode is marked the way the card marks its selected mode button.
    lv_obj_set_style_bg_color(b, lv_color_hex(accent), LV_STATE_CHECKED);
    lv_obj_add_event_cb(b, climateChipEvent, LV_EVENT_SHORT_CLICKED,
                        (void*)(uintptr_t)(idx * CLIM_MAX_MODES + i));
    showObj(b, false);
  }
}

constexpr int CLIM_GAP = 6;
// The MDI codepoints of the secondary line's glyphs: thermometer and water-percent.
constexpr uint32_t CLIM_CP_THERMO = 0xF050F, CLIM_CP_DROP = 0xF058E;

// The MDI glyph for an hvac_mode, used when the tile draws its chips as icons: power-off,
// fire, snowflake, water-percent, fan, sun-snowflake, thermostat-auto  -  thermostat as a
// fallback. All in the full MDI font the deck indexes (7447 glyphs).
static uint32_t climModeGlyph(const String& m) {
  if (m == "off") return 0xF0902;
  if (m == "heat" || m == "preheating") return 0xF0238;
  if (m == "cool") return 0xF0717;
  if (m == "dry") return 0xF058E;
  if (m == "fan_only") return 0xF0210;
  if (m == "heat_cool") return 0xF1796;
  if (m == "auto") return 0xF1B17;
  return 0xF0393;
}

// The content box and the density tiers from the tile's live size (fitTile set the
// padding; this reads it back like coverShade does). Tier 0 is today's button, tier 1
// earns a clock-font hero with one secondary line, tier 2 two pads flanking it, tier 3
// adds a mode-chip row along the bottom edge: pixel gates like fitButton's, cover's
// 44 px minimum hit target, and about 3x2 grid cells or more (spans are half-cells).
struct ClimBox {
  int cw = 0, ch = 0;   // content box
  int avail = 0;        // height left for header / hero / secondary once the chips take theirs
  int bh = 0, chipH = 0;
  bool hero = false, pads = false, chips = false;
  bool compact = false;  // below the hero size: the number alone, no header, keys or chips (#28)
};

static ClimBox climateBox(const TileRt& r, int nModes, bool chipRow) {
  ClimBox b;
  const int w = lv_obj_get_width(r.obj), h = lv_obj_get_height(r.obj);
  if (w <= 0 || h <= 0) return b;
  const int pad = lv_obj_get_style_pad_left(r.obj, LV_PART_MAIN);
  b.cw = w - 2 * pad;
  b.ch = h - 2 * pad;
  b.hero = b.ch >= 104 && b.cw >= 104;
  if (!b.hero) {
    b.compact = b.cw >= 56;  // the number's font decides below
    b.avail = b.ch;
    return b;
  }
  const bool keysOn = r.def->climOpts & CLIM_OPT_KEYS, modesOn = r.def->climOpts & CLIM_OPT_CHIPS;
  auto padsFit = [&](int ch) {
    const int bh = constrain(ch * 2 / 5, 36, 52);  // the tall-tile pad size from fitCover
    return bh >= 44 && b.cw - 2 * (bh + CLIM_GAP) >= 76;
  };

  // Mode chips: only at true large sizes, and only when every chip meets the 44 px hit
  // target. If both keys and chips fit they are shown together; if they cannot, the keys
  // win  -  unless they do not fit at all, in which case the chips take the row.
  const int cspan = lv_obj_get_style_grid_cell_column_span(r.obj, LV_PART_MAIN);
  const int rspan = lv_obj_get_style_grid_cell_row_span(r.obj, LV_PART_MAIN);
  if (modesOn && chipRow && cspan * rspan >= 24) {
    b.chipH = constrain(b.ch * 2 / 5, 44, 56);
    const int ch2 = b.ch - b.chipH - CLIM_GAP;
    if (ch2 >= 104 && (b.cw - (nModes - 1) * CLIM_GAP) / nModes >= 44 &&
        (!keysOn || padsFit(ch2) || !padsFit(b.ch))) {
      b.chips = true;
      b.avail = ch2;
    }
  }
  if (!b.chips) b.avail = b.ch;
  b.bh = constrain(b.avail * 2 / 5, 36, 52);
  b.pads = keysOn && padsFit(b.avail);
  return b;
}

// Today's rendering: the bind path's "Heat 21.5°" in sub, no hero; the mode tint stays (#28).
static void climatePlain(TileRt& r, int cw, int ch, uint32_t tint, const HaEntity* e) {
  // From the hero: sub held its mode word, the plain state text comes back.
  if (e && !r.def->sub.length() && r.climHero && !lv_obj_has_flag(r.climHero, LV_OBJ_FLAG_HIDDEN))
    lv_label_set_text(r.sub, climateTileText(*e, r.def->climateTemps).c_str());
  if (r.climHero) showObj(r.climHero, false);
  if (r.climDeg) showObj(r.climDeg, false);
  for (lv_obj_t* b : r.climBtns) showObj(b, false);
  for (lv_obj_t* l : r.climSec) showObj(l, false);
  for (lv_obj_t* b : r.climModeBtns) showObj(b, false);
  lv_obj_set_style_text_align(r.sub, LV_TEXT_ALIGN_RIGHT, 0);
  climateSetTint(r, tint);
  fitButton(r, cw, ch);
}

// The largest hero font for the digits: a clock font when it holds them and fits
// (digits only  -  the sign and degree come from their own labels), else deck_font_28.
static const lv_font_t* climHeroFont(const char* text, int roomW, int roomH) {
  bool digits = true;
  for (const char* p = text; *p && digits; p++) digits = isdigit((unsigned char)*p);
  if (digits && roomH >= lineH(&deck_font_clock_72) && roomW >= 150 &&
      textW(text, &deck_font_clock_72) <= roomW) return &deck_font_clock_72;
  if (digits && roomH >= lineH(&deck_font_clock_56) && textW(text, &deck_font_clock_56) <= roomW)
    return &deck_font_clock_56;
  return &deck_font_28;
}

// The tile's whole climate look: tier, tint, setpoint hero with its superscript degree,
// the secondary line, pads and mode chips. fitClimate calls it after laying out,
// applyHaToTile on every state change.
static void climateRender(TileRt& r, const HaEntity* given) {
  if (!r.climHero) return;
  HaEntity own;
  const HaEntity* e = given;
  if (!e && !(haGetEntity(r.def->entity, own) && (e = &own))) e = nullptr;

  String modes[CLIM_MAX_MODES];
  const int nModes = e ? climModes(r, *e, modes, CLIM_MAX_MODES) : 0;
  ClimBox b = climateBox(r, nModes, climateModeRow(*r.def, std::vector<String>(modes, modes + nModes)));
  if (b.cw <= 0) return;  // not laid out yet: SIZE_CHANGED comes back here

  // An off thermostat has no setpoint to show big - the room temperature takes the hero
  // instead, like a real dial going idle. The pads have nothing to nudge while off; the
  // mode chips stay so one tap turns it back on.
  const bool climOff = e && e->state == "off";
  if (climOff) b.pads = false;

  // The asked mode has arrived, or Home Assistant never reported it  -  the card's
  // s_climModeWant settle, on the tile.
  const bool mine = s_climTile.tile >= 0 && s_climTile.tile < (int)s_tiles.size() &&
                    &s_tiles[s_climTile.tile] == &r;
  if (e && mine && s_climTile.mode.length() &&
      (e->state == s_climTile.mode || millis() - s_climTile.modeMs >= CLIM_SETTLE_MS)) {
    s_climTile.mode = "";
    if (!isfinite(s_climTile.low) && !s_climTile.sent) climateTileWantClear();
  }

  // Too small, a fixed "sub" line of its own, no setpoint or nothing to show big, or the
  // tile's "temps" says no temperatures at all (#18): the plain tile.
  if (!(b.hero || b.compact) || r.def->sub.length() || !e ||
      !(climateHasSetpoint(*e) || (climOff && isfinite(e->current))) ||
      r.def->climateTemps == CLIMATE_TEMPS_NONE) {
    climatePlain(r, b.cw, b.ch, e && (r.def->climOpts & CLIM_OPT_TINT) ? climateTint(*e) : 0, e);
    return;
  }

  climateSetTint(r, (r.def->climOpts & CLIM_OPT_TINT) ? climateTint(*e) : 0);

  // The name and icon on a header line, the hero number centred under it; compact has no header.
  const lv_font_t* nf = b.compact && b.ch < 80 ? &deck_font_12 : &deck_font_14;
  const int hh = b.compact ? 0 : LV_MAX(lineH(nf), 22);
  const bool icon = r.def->icon != "none" && !b.compact;
  fitName(r.name, nf, 1);
  lv_obj_set_width(r.name, icon ? b.cw - 26 : b.cw);

  lv_obj_align(r.name, LV_ALIGN_TOP_LEFT, 0, 0);
  showObj(r.name, !b.compact);
  showObj(r.chip, icon);
  if (icon) {
    fitChip(r, 22, 0);
    lv_obj_align(r.chip, LV_ALIGN_TOP_RIGHT, 2, -2);
  }

  // The hero: the SETPOINT  -  what you set, like a thermostat dial. The asked value
  // shows until Home Assistant reports it or the settle ends; a heat/cool range reads
  // "19-24". Digits only here  -  the degree is its own label at the top-right.
  const float step = climateStep(*e);
  float lo = NAN, hi = NAN;
  if (mine && isfinite(s_climTile.low)) {
    lo = s_climTile.low;
    hi = s_climTile.high;
  } else if (climateRange(*e)) {
    lo = e->targetLow;
    hi = e->targetHigh;
  } else {
    lo = e->target;
  }
  char a[16], rangeBuf[16];
  if (climOff) climTempText(e->current, 0, a, sizeof(a));  // the room temp - no setpoint to round
  else climTempText(lo, step, a, sizeof(a));
  String heroTxt = a;
  if (isfinite(hi)) {
    climTempText(hi, step, rangeBuf, sizeof(rangeBuf));
    heroTxt += "-" + String(rangeBuf);
  }

  // The secondary line: "mode • [thermometer] indoor-temp • [droplet] humidity". The
  // bullets ride on the text labels; the glyphs are MDI codepoints in the icon font,
  // and humidity renders only when the entity reports current_humidity.
  const lv_font_t* gf = iconFont(16, CLIM_CP_THERMO);
  char cur[16];
  climTempText(e->current, 0, cur, sizeof(cur));
  String tempTxt = String(cur) + "\xC2\xB0";
  const bool haveHum = isfinite(e->humidity);
  char humBuf[8] = "";
  if (haveHum) snprintf(humBuf, sizeof(humBuf), "%d%%", (int)lroundf(e->humidity));
  const String modeTxt = climateWord(e->state);

  // Fit the line by dropping segments: humidity first, then the room temperature - which
  // joins only when the tile's "temps" shows one at all (#18), since the hero already is
  // the setpoint - then the mode word. A bullet rides on a label only where another
  // segment follows it.
  bool showHum = haveHum;
  const bool wantCur = r.def->climateTemps == CLIMATE_TEMPS_CURRENT ||
                       r.def->climateTemps == CLIMATE_TEMPS_BOTH ||
                       r.def->climateTemps == CLIMATE_TEMPS_STACKED;
  bool showCur = wantCur && !climOff && isfinite(e->current), showMode = modeTxt.length() > 0;
  if (b.compact) showHum = showCur = false;  // compact: the mode alone under the number
  char gTh[5], gDr[5];
  iconUtf8(CLIM_CP_THERMO, gTh);
  iconUtf8(CLIM_CP_DROP, gDr);
  constexpr int SEC_GAP = 3;

  struct Seg { lv_obj_t* o; const char* t; const lv_font_t* f; };
  Seg cand[5];
  String modeFull, tempFull;  // texts with their trailing bullet; alive until the layout below
  auto buildSec = [&](bool mode, bool cur2, bool hum) -> int {
    modeFull = modeTxt + ((cur2 || hum) ? "  \xE2\x80\xA2" : "");
    tempFull = tempTxt + (hum ? "  \xE2\x80\xA2" : "");
    int n = 0;
    if (mode) cand[n++] = {r.sub, modeFull.c_str(), nf};
    if (cur2) {
      if (gf) cand[n++] = {r.climSec[0], gTh, gf};
      cand[n++] = {r.climSec[1], tempFull.c_str(), nf};
    }
    if (hum) {
      if (gf) cand[n++] = {r.climSec[2], gDr, gf};
      cand[n++] = {r.climSec[3], humBuf, nf};
    }
    return n;
  };
  auto secTotal = [&](int n) {
    int total = 0;
    for (int i = 0; i < n; i++) total += textW(cand[i].t, cand[i].f) + (i ? SEC_GAP : 0);
    return total;
  };
  const int roomSec = b.cw - 8;
  int nSeg = buildSec(showMode, showCur, showHum);
  if (secTotal(nSeg) > roomSec && showHum) nSeg = buildSec(showMode, showCur, showHum = false);
  if (secTotal(nSeg) > roomSec && showCur) nSeg = buildSec(showMode, showCur = false, showHum);
  if (secTotal(nSeg) > roomSec && showMode) nSeg = buildSec(showMode = false, showCur, showHum);

  // Hero font and centring in what the header, the secondary line and the chips leave.
  int secH = lineH(nf) + 2;
  if (gf && lineH(gf) + 2 > secH) secH = lineH(gf) + 2;
  const char* num = heroTxt.c_str();
  const int dw = textW("\xC2\xB0", &deck_font_28);
  const int roomW = b.pads ? b.cw - 2 * (b.bh + CLIM_GAP) : b.cw;
  const lv_font_t* hf = climHeroFont(num, roomW - dw, b.avail - hh - secH);
  if (b.compact) {  // the number first: the line under it goes when both do not fit
    const bool digitFont = hf == &deck_font_clock_56 || hf == &deck_font_clock_72;
    if (!digitFont && (textW(num, hf) + dw > roomW || lineH(hf) > b.avail)) {
      hf = &deck_font_20;
      if (textW(num, hf) + textW("\xC2\xB0", hf) > roomW || lineH(hf) > b.avail) {
        climatePlain(r, b.cw, b.ch, (r.def->climOpts & CLIM_OPT_TINT) ? climateTint(*e) : 0, e);
        return;
      }
    }
    if (lineH(hf) + secH > b.avail) {
      nSeg = 0;
      showMode = false;
      secH = 0;
    }
  }
  // Clock fonts hold digits only, so the degree rides its own label at the top-right
  // like weather bigTemp; any other hero font carries it inline, as weather does too.
  const bool clock = hf == &deck_font_clock_56 || hf == &deck_font_clock_72;
  String heroFull = clock ? heroTxt : heroTxt + "\xC2\xB0";
  setFont(r.climHero, hf);
  lv_label_set_text(r.climHero, heroFull.c_str());

  // Centre the number block (digits + degree) in what the pads leave free. The degree
  // sits at its top-right, superscript-style: weather's bigTemp drops it a tenth of the
  // line height from the digits' top.
  // Stack by the label's full box height: the clock fonts fill their line boxes, so
  // leaving a quarter of it as digit-free "air" let the secondary line ride into the
  // bottom of the digits on big tiles.
  const int hl = lineH(hf);
  int y0 = hh + (b.avail - hh - hl - secH) / 2;
  if (y0 < hh) y0 = hh;
  const int nw = textW(heroFull.c_str(), hf);
  const int x0 = b.pads ? b.bh + CLIM_GAP : 0;
  lv_obj_set_pos(r.climHero, x0 + (b.cw - 2 * x0 - nw - (clock ? dw : 0)) / 2, y0);
  showObj(r.climHero, true);
  showObj(r.climDeg, clock);
  if (clock) {
    setFont(r.climDeg, &deck_font_28);
    lv_label_set_text(r.climDeg, "\xC2\xB0");
    lv_obj_set_pos(r.climDeg, x0 + (b.cw - 2 * x0 - nw - dw) / 2 + nw + 1, y0 + lineH(hf) / 10);
  }

  // Lay the secondary segments out left to right, centred as a block under the hero.
  for (lv_obj_t* l : r.climSec) showObj(l, false);
  if (!showMode) showObj(r.sub, false);
  int total = 0;
  for (int i = 0; i < nSeg; i++) total += textW(cand[i].t, cand[i].f) + (i ? SEC_GAP : 0);
  const int secY = y0 + hl + 2;
  int x = (b.cw - total) / 2;
  for (int i = 0; i < nSeg; i++) {
    setFont(cand[i].o, cand[i].f);
    lv_label_set_text(cand[i].o, cand[i].t);
    const int w = textW(cand[i].t, cand[i].f);
    // The reused sub line may still have fitButton's width, padding, text align and corner align.
    lv_obj_set_size(cand[i].o, w + 2, lineH(cand[i].f));
    lv_obj_set_style_pad_hor(cand[i].o, 0, 0);
    lv_obj_set_style_text_align(cand[i].o, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(cand[i].o, LV_ALIGN_TOP_LEFT, x, secY + (secH - lineH(cand[i].f)) / 2);
    showObj(cand[i].o, true);
    x += w + SEC_GAP;
  }

  for (int i = 0; i < 2; i++) {
    showObj(r.climBtns[i], b.pads);
    if (!b.pads) continue;
    lv_obj_set_size(r.climBtns[i], b.bh, b.bh);
    lv_obj_set_pos(r.climBtns[i], i ? b.cw - b.bh : 0, y0 + hl / 2 - b.bh / 2);
  }

  // The mode chips along the bottom edge; the active one (asked-or-reported) is marked.
  String active = e->state;
  if (mine && s_climTile.mode.length()) active = s_climTile.mode;
  const int chipW = b.chips ? (b.cw - (nModes - 1) * CLIM_GAP) / nModes : 0;
  for (int i = 0; i < CLIM_MAX_MODES; i++) {
    const bool on = b.chips && i < nModes;
    showObj(r.climModeBtns[i], on);
    if (!on) continue;
    lv_obj_set_size(r.climModeBtns[i], chipW, b.chipH);
    lv_obj_set_pos(r.climModeBtns[i], i * (chipW + CLIM_GAP), b.ch - b.chipH);
    lv_obj_t* l = lv_obj_get_child(r.climModeBtns[i], 0);
    // Words or MDI glyphs per the tile's option; either way centred in the chip. A
    // glyph that cannot be drawn falls back to its word rather than showing a box.
    const bool icons = r.def->climOpts & CLIM_OPT_ICONS;
    char gbuf[5];
    const lv_font_t* gfont = nullptr;
    if (icons) {
      gfont = iconFont(constrain(b.chipH * 2 / 5, 18, 24), climModeGlyph(modes[i]));
      if (gfont) iconUtf8(climModeGlyph(modes[i]), gbuf);
    }
    if (gfont) {
      setFont(l, gfont);
      lv_label_set_text(l, gbuf);
    } else {
      setFont(l, &deck_font_14);
      lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_width(l, chipW - 8);
      lv_label_set_text(l, climateWord(modes[i]).c_str());
    }
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(l);
    if (modes[i] == active) lv_obj_add_state(r.climModeBtns[i], LV_STATE_CHECKED);
    else lv_obj_remove_state(r.climModeBtns[i], LV_STATE_CHECKED);
  }
}

void fitClimate(TileRt& r, int cw, int ch) {
  (void)cw;
  (void)ch;
  climateRender(r);
}

// The bind path's hook: called wherever a climate tile's state text updates.
void applyClimate(TileRt& r, const HaEntity& e) {
  if (s_climTile.tile >= 0 && s_climTile.tile < (int)s_tiles.size() && &s_tiles[s_climTile.tile] == &r) {
    // Gone, or Home Assistant reported the asked value: it no longer stands.
    if (!climAvail(e) || !climateHasSetpoint(e)) climateTileWantClear();
    else if (s_climTile.sent && isfinite(s_climTile.low)) {
      const float tol = climateStep(e) / 2;
      const bool same = isfinite(s_climTile.high)
                            ? fabsf(e.targetLow - s_climTile.low) < tol && fabsf(e.targetHigh - s_climTile.high) < tol
                            : fabsf(e.target - s_climTile.low) < tol;
      if (same) climateTileWantClear();
    }
  }
  climateRender(r, &e);
}

}  // namespace deckui
