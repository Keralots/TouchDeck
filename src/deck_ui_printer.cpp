// Deck UI: Bambu printer tiles.
#include "deck_ui_int.h"

namespace deckui {

// --- Printer tiles --------------------------------------------------------------------
// Bambu printers (deck_bambu): flex layouts inside the tile, so any grid size
// works; fitPrinter only picks fonts and drops what does not fit.
constexpr uint32_t C_PRN_OK = 0x4ADE80;    // printing
constexpr uint32_t C_PRN_BLUE = 0x7DB5FF;  // progress, idle

constexpr uint32_t C_PRN_BADGE_TEXT = 0x0B0F1C;
constexpr int HERO_HEAD = 10;              // glowing nozzle on the hero fill's edge, without its glow
constexpr uint32_t HERO_HEAD_MS = 1600;    // one run along the edge

PrinterState* s_prn[MAX_PRINTERS] = {};  // last copy per s_cfg.printers index (PSRAM)
bool s_prnHave[MAX_PRINTERS] = {};

// Per printer: job edges for the bed cooled alert and the print's energy, the
// last error alerted. Reset when the printer at that index changes.
// Energy of a print, NVS "prnkwh" e_<id>: the meter at the job start and the
// last job's use, each tagged with prnJobHash() so another job or meter never
// borrows them (a restart mid-print keeps the start).
struct PrnEnergy {
  float start = NAN;
  uint32_t startHash = 0;
  float last = NAN;
  uint32_t lastHash = 0;
};

// Per printer id: job edges, the energy record and the errors already announced.
constexpr uint8_t PRN_ANNOUNCED = 16;
struct PrnTrack {
  String id;
  bool seen = false, job = false, cool = false, loaded = false;
  bool startLive = false;  // this session saw the job start (its name may follow the state)
  bool follow = false;     // its print shows the printer page (printerSettings.follow)
  uint32_t goMs = 0;       // follow: when the slide to its page was asked for, 0 = done
  uint32_t endMs = 0;      // follow: when the job ended, 0 = still running
  uint32_t cooledMs = 0;   // follow: when the bed was cool after the job, 0 = not yet
  uint32_t jobMs = 0;      // last time a job was seen, 0 = none since boot
  PrnEnergy energy;
  uint64_t announced[PRN_ANNOUNCED];  // PrinterAlert::key(), oldest first
  uint8_t nAnnounced = 0;
};
PrnTrack s_track[MAX_PRINTERS];

// A timestamp that is never 0 (= unset) and never ahead of millis().
uint32_t prnStamp() {
  const uint32_t ms = millis();
  return ms ? ms : UINT32_MAX;
}
String s_prnToast;  // waits for the photo frame to end

const PrnTrack* prnTrack(const String& id) {
  for (const PrnTrack& t : s_track)
    if (t.id.length() && t.id == id) return &t;
  return nullptr;
}

// The job name and the energy meter, so a stored reading belongs to one job on one meter.
uint32_t prnJobHash(const PrinterState& s, const String& meter) {
  uint32_t h = 2166136261u;
  for (const char* c = s.job; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
  h = (h ^ 0xFF) * 16777619u;
  for (size_t i = 0; i < meter.length(); i++) h = (h ^ (uint8_t)meter[i]) * 16777619u;
  return h | 1;
}

const PrinterState* printerFor(const String& id) {
  for (size_t i = 0; i < s_cfg.printers.size() && i < MAX_PRINTERS; i++)
    if (s_cfg.printers[i].id == id) return s_prnHave[i] ? s_prn[i] : nullptr;
  return nullptr;
}

const PrinterState* printerFor(const TileDef& d) { return printerFor(d.printer); }

const PrinterDef* printerDef(const String& id) {
  for (const PrinterDef& p : s_cfg.printers)
    if (p.id == id) return &p;
  return nullptr;
}

void readPrinters() {
  for (size_t i = 0; i < s_cfg.printers.size() && i < MAX_PRINTERS; i++) {
    if (!s_prn[i]) {
      void* mem = heap_caps_malloc(sizeof(PrinterState), MALLOC_CAP_SPIRAM);
      if (!mem) continue;
      s_prn[i] = new (mem) PrinterState();
    }
    s_prnHave[i] = printerRead(s_cfg.printers[i].id, *s_prn[i]);
  }
}

lv_obj_t* prnBox(lv_obj_t* parent, lv_flex_flow_t flow) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_remove_flag(o, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  lv_obj_set_flex_flow(o, flow);
  return o;
}

lv_obj_t* prnLabel(lv_obj_t* parent, const lv_font_t* f, lv_opa_t opa) {
  lv_obj_t* l = lv_label_create(parent);
  lv_label_set_text(l, "");
  setFont(l, f);
  if (opa != LV_OPA_COVER) lv_obj_set_style_text_opa(l, opa, 0);
  return l;
}

lv_obj_t* prnBar(lv_obj_t* parent, int h) {
  lv_obj_t* b = lv_bar_create(parent);
  lv_obj_set_size(b, lv_pct(100), h);
  lv_bar_set_range(b, 0, 100);
  lv_obj_set_style_radius(b, h / 2, LV_PART_MAIN);
  lv_obj_set_style_radius(b, h / 2, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(b, lv_color_white(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(b, LV_OPA_20, LV_PART_MAIN);
  lv_obj_set_style_bg_color(b, lv_color_hex(C_PRN_BLUE), LV_PART_INDICATOR);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
  return b;
}

// The hero's state and door badges.
lv_obj_t* prnBadgeLabel(lv_obj_t* parent) {
  lv_obj_t* l = prnLabel(parent, &deck_font_12, LV_OPA_COVER);
  lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(l, 7, 0);
  lv_obj_set_style_pad_hor(l, 6, 0);
  lv_obj_set_style_pad_ver(l, 1, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(C_PRN_BADGE_TEXT), 0);
  return l;
}

// Column layout: the first child grows, so the rest sits at the bottom.
void prnColumn(lv_obj_t* t) {
  lv_obj_set_flex_flow(t, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(t, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(t, 4, 0);
}

lv_obj_t* prnSwatch(lv_obj_t* parent, int radius) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_remove_flag(o, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(o, 1, 0);
  lv_obj_set_style_border_color(o, lv_color_white(), 0);
  lv_obj_set_style_border_opa(o, LV_OPA_30, 0);
  return o;
}

// One slot of the All slots strip.
void prnSlotBar(lv_obj_t* row) {
  lv_obj_t* bar = prnSwatch(row, 5);
  lv_obj_set_size(bar, 0, lv_pct(100));
  lv_obj_set_flex_grow(bar, 1);
  lv_obj_set_style_border_opa(bar, (lv_opa_t)(255 * 28 / 100), 0);
}

// An AMS slot card, tinted with its filament; the level fills it from the bottom.
// Children: level, job dot, text box (type, remaining), slot number, drying mark.
lv_obj_t* prnAmsCard(lv_obj_t* detail) {
  // Width from fitPrinter, never flex grow: LVGL keeps a grown width after the
  // row turns into the staggered layout.
  lv_obj_t* card = prnBox(detail, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_size(card, 0, lv_pct(100));
  lv_obj_set_flex_align(card, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_radius(card, 8, 0);
  // The active slot's ring is drawn inside, over the level: an outline
  // would be clipped by the row on three sides.
  lv_obj_set_style_border_post(card, true, 0);
  lv_obj_t* level = prnBox(card, LV_FLEX_FLOW_ROW);
  lv_obj_add_flag(level, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_style_radius(level, 8, 0);
  lv_obj_align(level, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  lv_obj_t* dot = prnBox(card, LV_FLEX_FLOW_ROW);
  lv_obj_add_flag(dot, LV_OBJ_FLAG_FLOATING);
  lv_obj_set_size(dot, 5, 5);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_align(dot, LV_ALIGN_TOP_RIGHT, -5, 5);
  lv_obj_t* text = prnBox(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_size(text, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_style_pad_hor(text, 4, 0);
  lv_obj_set_style_pad_bottom(text, 3, 0);
  lv_obj_t* type = prnLabel(text, &deck_font_12, LV_OPA_COVER);
  lv_obj_set_width(type, lv_pct(100));
  lv_label_set_long_mode(type, LV_LABEL_LONG_MODE_DOTS);
  // Tighten the font's spare leading so both lines fit low in the card.
  lv_obj_t* remain = prnLabel(text, &deck_font_12, (lv_opa_t)(255 * 85 / 100));
  lv_obj_set_style_margin_top(remain, -4, 0);
  lv_obj_t* num = prnLabel(card, &deck_font_12, LV_OPA_70);
  lv_obj_add_flag(num, (lv_obj_flag_t)(LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN));
  lv_obj_align(num, LV_ALIGN_TOP_LEFT, 5, 2);
  lv_obj_t* heat = prnLabel(card, &deck_font_12, LV_OPA_COVER);  // the slot is being dried
  lv_obj_add_flag(heat, (lv_obj_flag_t)(LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN));
  lv_obj_set_style_text_color(heat, lv_color_hex(C_PRN_HEAT), 0);
  if (const uint32_t cp = iconCodepoint("mdi:heat-wave"))
    if (const lv_font_t* f = iconFont(14)) {
      char g[5];
      iconUtf8(cp, g);
      setFont(heat, f);
      lv_label_set_text(heat, g);
    }
  return card;
}

void makePrinterContent(TileRt& r, lv_obj_t* t) {
  const TileDef& d = *r.def;
  prnColumn(t);
  switch (d.show) {
    case PS_AMS: {
      lv_obj_set_style_pad_row(t, 2, 0);
      r.px[0] = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(r.px[0], lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_flex_align(r.px[0], LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_column(r.px[0], 4, 0);
      r.name = prnLabel(r.px[0], &deck_font_12, LV_OPA_COVER);
      lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_flex_grow(r.name, 1);
      r.px[1] = prnBox(r.px[0], LV_FLEX_FLOW_ROW);
      lv_obj_set_size(r.px[1], LV_SIZE_CONTENT, LV_SIZE_CONTENT);
      lv_obj_set_flex_align(r.px[1], LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_column(r.px[1], 3, 0);
      r.icon = prnLabel(r.px[1], &deck_font_12, LV_OPA_70);
      const uint32_t cp = iconCodepoint("mdi:water-percent");
      const lv_font_t* f = cp ? iconFont(14) : nullptr;
      if (f) {
        char u[5];
        iconUtf8(cp, u);
        setFont(r.icon, f);
        lv_label_set_text(r.icon, u);
      } else lv_label_set_text(r.icon, "RH");
      r.sub = prnLabel(r.px[1], &deck_font_12, LV_OPA_70);
      r.unit = prnLabel(r.px[1], &deck_font_12, LV_OPA_60);
      lv_obj_set_style_margin_left(r.unit, 3, 0);
      r.detail = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_width(r.detail, lv_pct(100));
      lv_obj_set_flex_grow(r.detail, 1);
      lv_obj_set_style_pad_column(r.detail, 4, 0);
      lv_obj_set_style_pad_top(r.detail, 2, 0);
      lv_obj_set_flex_align(r.detail, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
      for (int i = 0; i < 4; i++) prnAmsCard(r.detail);  // more when a unit has them (AMS 3H)
      break;
    }
    case PS_SLOTS: {
      lv_obj_t* top = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(top, lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_column(top, 5, 0);
      r.name = prnLabel(top, &deck_font_12, LV_OPA_70);
      lv_label_set_text(r.name, tx(L_PRN_FILAMENT));
      r.chip = prnSwatch(top, LV_RADIUS_CIRCLE);
      lv_obj_set_size(r.chip, 8, 8);
      r.sub = prnLabel(top, &deck_font_12, LV_OPA_COVER);
      lv_obj_set_flex_grow(r.sub, 1);
      lv_label_set_long_mode(r.sub, LV_LABEL_LONG_MODE_DOTS);
      r.unit = prnLabel(top, &deck_font_12, LV_OPA_60);
      r.detail = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_width(r.detail, lv_pct(100));
      lv_obj_set_flex_grow(r.detail, 1);
      lv_obj_set_style_pad_column(r.detail, 8, 0);
      // Keep every group's bars allocated, including slots not reported yet.
      for (int u = 0; u < PRN_AMS_UNITS; u++) {
        lv_obj_t* group = prnBox(r.detail, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_size(group, 0, lv_pct(100));
        lv_obj_set_flex_grow(group, 40);
        lv_obj_set_style_pad_row(group, 2, 0);
        lv_obj_t* row = prnBox(group, LV_FLEX_FLOW_ROW);
        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_flex_grow(row, 1);
        lv_obj_set_style_pad_column(row, 3, 0);
        for (int i = 0; i < 4; i++) prnSlotBar(row);  // more when a unit has them (AMS 3H)
        lv_obj_t* name = prnLabel(group, &deck_font_12, LV_OPA_60);
        lv_obj_set_width(name, lv_pct(100));
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
      }
      break;
    }
    case PS_SUMMARY: {
      lv_obj_t* top = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(top, lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_column(top, 5, 0);
      lv_obj_set_flex_grow(top, 1);
      r.px[0] = prnSwatch(top, LV_RADIUS_CIRCLE);
      lv_obj_set_size(r.px[0], 7, 7);
      r.name = prnLabel(top, &deck_font_14, LV_OPA_COVER);
      lv_label_set_text(r.name, printerDef(d.printer) ? printerDef(d.printer)->name.c_str() : d.printer.c_str());
      lv_obj_set_flex_grow(r.name, 1);
      lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_DOTS);
      r.px[1] = prnLabel(top, &deck_font_12, LV_OPA_70);
      r.px[2] = prnSwatch(top, LV_RADIUS_CIRCLE);
      lv_obj_set_size(r.px[2], 8, 8);
      lv_obj_t* mid = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(mid, lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_flex_align(mid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
      lv_obj_set_style_pad_column(mid, 6, 0);
      r.sub = prnLabel(mid, &deck_font_28, LV_OPA_COVER);
      lv_obj_set_flex_grow(r.sub, 1);
      lv_label_set_long_mode(r.sub, LV_LABEL_LONG_MODE_DOTS);
      r.unit = prnLabel(mid, &deck_font_14, LV_OPA_COVER);
      lv_obj_set_style_text_color(r.unit, lv_color_hex(C_PRN_HEAT), 0);
      lv_obj_set_style_pad_bottom(r.unit, 3, 0);
      r.viz = prnBar(t, 5);
      break;
    }
    case PS_RING: {  // the ring itself: progressDraw
      lv_obj_set_flex_align(t, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      r.name = prnLabel(t, &deck_font_12, LV_OPA_70);
      lv_label_set_text(r.name, printerDef(d.printer) ? printerDef(d.printer)->name.c_str() : d.printer.c_str());
      r.sub = prnLabel(t, &deck_font_28, LV_OPA_COVER);
      r.unit = prnLabel(t, &deck_font_14, LV_OPA_70);
      for (lv_obj_t* l : {r.name, r.sub, r.unit}) {
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
      }
      break;
    }
    case PS_HERO: {
      // Progress fills the whole tile from its edge (r.chip), like a slider
      // fill, with a lit front edge (r.icon). While printing, heroTick runs
      // a nozzle in the filament's colour (r.detail, prnFxMake) up and down that edge.
      r.chip = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_add_flag(r.chip, (lv_obj_flag_t)(LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN));
      lv_obj_set_style_radius(r.chip, lv_obj_get_style_radius(t, LV_PART_MAIN), 0);
      lv_obj_set_style_bg_opa(r.chip, s_theme == THEME_DAYLIGHT ? LV_OPA_40 : LV_OPA_50, 0);
      r.icon = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_add_flag(r.icon, (lv_obj_flag_t)(LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN));
      lv_obj_set_style_radius(r.icon, 1, 0);
      lv_obj_set_style_bg_opa(r.icon, LV_OPA_COVER, 0);
      lv_obj_set_style_shadow_width(r.icon, 12, 0);
      lv_obj_set_style_shadow_spread(r.icon, 1, 0);
      lv_obj_set_style_shadow_opa(r.icon, LV_OPA_60, 0);
      lv_obj_t* top = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(top, lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_column(top, 8, 0);
      lv_obj_set_flex_grow(top, 1);
      lv_obj_set_flex_align(t, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
      r.name = prnBadgeLabel(top);  // state badge
      r.sub = prnLabel(top, &deck_font_14, LV_OPA_COVER);  // job
      lv_label_set_long_mode(r.sub, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_flex_grow(r.sub, 1);
      r.unit = prnLabel(top, &deck_font_12, LV_OPA_70);  // printer name
      lv_label_set_text(r.unit, printerDef(d.printer) ? printerDef(d.printer)->name.c_str() : "");
      r.px[3] = prnBadgeLabel(top);  // door, while open
      lv_label_set_text(r.px[3], tx(L_PRN_B_DOOR_OPEN));
      lv_obj_set_style_bg_color(r.px[3], lv_color_hex(C_PRN_HEAT), 0);
      lv_obj_add_flag(r.px[3], LV_OBJ_FLAG_HIDDEN);
      lv_obj_t* mid = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(mid, lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_flex_align(mid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
      lv_obj_set_style_pad_column(mid, 10, 0);
      r.px[0] = prnLabel(mid, &deck_font_28, LV_OPA_COVER);  // time left
      r.px[1] = prnLabel(mid, &deck_font_20, LV_OPA_70);     // "ETA 17:28", on the time's baseline
      lv_obj_set_style_pad_bottom(r.px[1], deck_font_28.base_line - deck_font_20.base_line, 0);
      lv_label_set_long_mode(r.px[1], LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_flex_grow(r.px[1], 1);
      r.px[2] = prnLabel(mid, &deck_font_20, LV_OPA_COVER);  // percent
      lv_obj_set_style_text_color(r.px[2], lv_color_hex(C_PRN_BLUE), 0);
      break;
    }
    case PS_NOZZLE:
    case PS_BED:
    case PS_CHAMBER:
    case PS_FAN:
    case PS_AMS_CLIMATE: {
      // Fan and AMS climate share the temperature layout; the fan picture (prnfx)
      // or the climate icon go before the name, "Drying" after it.
      lv_obj_t* top = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(top, lv_pct(100), LV_SIZE_CONTENT);
      lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_flex_grow(top, 1);
      lv_obj_set_flex_align(t, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
      if (d.show == PS_FAN || d.show == PS_AMS_CLIMATE) lv_obj_set_style_pad_column(top, 5, 0);
      if (d.show == PS_AMS_CLIMATE) r.icon = prnLabel(top, &deck_font_14, LV_OPA_70);
      r.name = prnLabel(top, &deck_font_12, LV_OPA_70);
      lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_flex_grow(r.name, 1);
      if (d.show == PS_AMS_CLIMATE) {
        r.px[1] = prnLabel(top, &deck_font_12, LV_OPA_COVER);
        lv_obj_set_style_text_color(r.px[1], lv_color_hex(C_PRN_HEAT), 0);
      }
      // The nozzle that is printing (dual nozzle printers).
      r.px[0] = lv_obj_create(top);
      lv_obj_remove_style_all(r.px[0]);
      lv_obj_set_size(r.px[0], 8, 8);
      lv_obj_set_style_radius(r.px[0], LV_RADIUS_CIRCLE, 0);
      lv_obj_set_style_bg_opa(r.px[0], LV_OPA_COVER, 0);
      lv_obj_set_style_bg_color(r.px[0], lv_color_hex(C_PRN_HEAT), 0);
      lv_obj_add_flag(r.px[0], LV_OBJ_FLAG_HIDDEN);
      lv_obj_t* row = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
      lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
      lv_obj_set_style_pad_column(row, 3, 0);
      r.sub = prnLabel(row, &deck_font_28, LV_OPA_COVER);
      r.unit = prnLabel(row, &deck_font_14, LV_OPA_60);
      lv_obj_set_style_pad_bottom(r.unit, 4, 0);
      r.viz = prnBar(t, 3);
      break;
    }
    case PS_FILAMENT: {
      lv_obj_set_flex_flow(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_flex_align(t, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_column(t, 12, 0);
      r.chip = lv_obj_create(t);  // the spool's colour
      lv_obj_remove_style_all(r.chip);
      lv_obj_set_size(r.chip, 44, 44);
      lv_obj_set_style_radius(r.chip, LV_RADIUS_CIRCLE, 0);
      lv_obj_set_style_bg_opa(r.chip, LV_OPA_COVER, 0);
      lv_obj_set_style_border_width(r.chip, 2, 0);
      lv_obj_set_style_border_color(r.chip, lv_color_white(), 0);
      lv_obj_set_style_border_opa(r.chip, LV_OPA_80, 0);
      lv_obj_t* col = prnBox(t, LV_FLEX_FLOW_COLUMN);
      lv_obj_set_height(col, LV_SIZE_CONTENT);
      lv_obj_set_flex_grow(col, 1);
      lv_obj_set_style_pad_row(col, 2, 0);
      r.name = prnLabel(col, &deck_font_12, LV_OPA_70);
      lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_width(r.name, lv_pct(100));
      r.sub = prnLabel(col, &deck_font_20, LV_OPA_COVER);
      lv_label_set_long_mode(r.sub, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_width(r.sub, lv_pct(100));
      r.viz = prnBar(col, 4);
      lv_obj_set_style_margin_top(r.viz, 4, 0);
      // The next filaments of the job.
      lv_obj_t* next = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(next, LV_SIZE_CONTENT, lv_pct(80));
      lv_obj_set_style_pad_column(next, 3, 0);
      r.px[3] = next;
      for (int i = 0; i < 3; i++) {
        r.px[i] = lv_obj_create(next);
        lv_obj_remove_style_all(r.px[i]);
        lv_obj_set_size(r.px[i], 12, lv_pct(100));
        lv_obj_set_style_radius(r.px[i], 4, 0);
        lv_obj_set_style_bg_opa(r.px[i], LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(r.px[i], 1, 0);
        lv_obj_set_style_border_color(r.px[i], lv_color_white(), 0);
        lv_obj_set_style_border_opa(r.px[i], LV_OPA_30, 0);
        lv_obj_add_flag(r.px[i], LV_OBJ_FLAG_HIDDEN);
      }
      break;
    }
    case PS_LAYER: {
      // Half-height row: an icon instead of the word, which does not fit beside the count.
      const uint32_t cp = iconCodepoint("mdi:layers");
      const lv_font_t* f = cp ? iconFont(18) : nullptr;
      if (f) {
        r.chip = lv_obj_create(t);
        lv_obj_remove_flag(r.chip, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
        lv_obj_set_size(r.chip, 24, 24);
        lv_obj_set_style_radius(r.chip, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(r.chip, 0, 0);
        lv_obj_set_style_pad_all(r.chip, 0, 0);
        styleIconChip(r.chip, C_PRN_BLUE);
        r.icon = lv_label_create(r.chip);
        lv_obj_center(r.icon);
        char u[5];
        iconUtf8(cp, u);
        lv_obj_set_style_text_font(r.icon, f, 0);
        lv_label_set_text(r.icon, u);
      }
      r.name = prnLabel(t, &deck_font_12, LV_OPA_70);
      lv_label_set_text(r.name, tx(L_PRN_LAYER));
      lv_obj_set_flex_grow(r.name, 1);
      r.sub = prnLabel(t, &deck_font_20, LV_OPA_COVER);
      r.unit = prnLabel(t, &deck_font_12, LV_OPA_60);
      lv_label_set_long_mode(r.unit, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_width(r.unit, lv_pct(100));
      break;
    }
    case PS_LIGHT: {
      r.chip = lv_obj_create(t);
      lv_obj_remove_flag(r.chip, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
      lv_obj_set_size(r.chip, 30, 30);
      lv_obj_set_style_radius(r.chip, LV_RADIUS_CIRCLE, 0);
      lv_obj_set_style_border_width(r.chip, 0, 0);
      lv_obj_set_style_pad_all(r.chip, 0, 0);
      styleIconChip(r.chip, C_PRN_HEAT);
      r.icon = lv_label_create(r.chip);
      lv_obj_center(r.icon);
      const uint32_t cp = iconCodepoint("mdi:lightbulb");
      const lv_font_t* f = cp ? iconFont(18) : nullptr;
      if (f) {
        char u[5];
        iconUtf8(cp, u);
        lv_obj_set_style_text_font(r.icon, f, 0);
        lv_label_set_text(r.icon, u);
      } else lv_label_set_text(r.icon, LV_SYMBOL_CHARGE);
      lv_obj_set_flex_grow(r.chip, 0);
      lv_obj_t* fill = prnBox(t, LV_FLEX_FLOW_ROW);
      lv_obj_set_size(fill, 1, 1);
      lv_obj_set_flex_grow(fill, 1);
      r.name = prnLabel(t, &deck_font_14, LV_OPA_COVER);
      lv_label_set_text(r.name, tx(L_QP_LIGHT));
      r.sub = prnLabel(t, &deck_font_12, LV_OPA_70);
      break;
    }
  }
  prnFxMake(r, t);
}

// A label cut with dots must have a fixed height, or it wraps instead.
void prnOneLine(lv_obj_t* l) {
  if (l) lv_obj_set_height(l, lineH(lv_obj_get_style_text_font(l, LV_PART_MAIN)));
}

// Hero fill geometry for r.frac; it starts at the tile edge, outside the padding.
void prnHeroFill(TileRt& r) {
  const int w = lv_obj_get_width(r.obj), h = lv_obj_get_height(r.obj);
  if (w <= 0) return;  // not laid out yet: SIZE_CHANGED comes back here
  const int pad = lv_obj_get_style_pad_left(r.obj, LV_PART_MAIN);
  const int rad = lv_obj_get_style_radius(r.obj, LV_PART_MAIN);
  const int fw = (int)lroundf(w * r.frac);
  // The percent takes the fill's colour until the fill reaches under it.
  lv_area_t tile, pct;
  lv_obj_get_coords(r.obj, &tile);
  lv_obj_get_coords(r.px[2], &pct);
  const bool under = pct.x2 > pct.x1 && tile.x1 + fw >= pct.x1 - 4;
  const lv_color_t ink = under ? lv_color_hex(C_TEXT) : lv_obj_get_style_bg_color(r.chip, LV_PART_MAIN);
  if (!lv_color_eq(lv_obj_get_style_text_color(r.px[2], LV_PART_MAIN), ink)) lv_obj_set_style_text_color(r.px[2], ink, 0);
  showObj(r.chip, fw > 0);
  showObj(r.icon, fw > rad && fw < w && h > 2 * rad);
  if (fw <= 0) return;
  lv_obj_set_pos(r.chip, -pad, -pad);
  lv_obj_set_size(r.chip, fw, h);
  if (r.detail) lv_obj_set_pos(r.detail, fw - pad - 1 - HERO_DOT / 2, -pad);
  lv_obj_set_pos(r.icon, fw - pad - 2, rad - pad);
  lv_obj_set_size(r.icon, 2, LV_MAX(1, h - 2 * rad));
}

// A dropped link usually comes back within seconds (internal RAM runs short
// during portal loads), so tiles keep the last state for a while first.
constexpr uint32_t PRN_GRACE_MS = 15000;
uint32_t s_prnGraceAt = 0;  // printerSync re-applies then: the grace ran out

bool prnShown(const PrinterState* s) {
  if (!s || !s->lastReportMs) return false;
  if (s->link == PRN_ONLINE) return true;
  const uint32_t age = millis() - s->lastReportMs;
  if (age >= PRN_GRACE_MS) return false;
  const uint32_t at = millis() + (PRN_GRACE_MS - age);
  if (!s_prnGraceAt || (int32_t)(at - s_prnGraceAt) > 0) s_prnGraceAt = at;
  return true;
}

// Any printer with a job (preparing, printing or paused), for presence.
bool printersJobActive() {
  for (size_t i = 0; i < s_cfg.printers.size() && i < MAX_PRINTERS; i++) {
    const PrinterState* s = s_prnHave[i] ? s_prn[i] : nullptr;
    if (!prnShown(s)) continue;
    const char* st = s->gcodeState;
    if (!strcmp(st, "RUNNING") || !strcmp(st, "PREPARE") || !strcmp(st, "SLICING") || !strcmp(st, "PAUSE"))
      return true;
  }
  return false;
}

// "when": {"printer"}: the printer reports; printing: a job now or within idleMin of the last one.
// "printer": "*" holds while it holds for any printer.
bool printerWhenWanted(const WhenDef& w) {
  for (size_t i = 0; i < s_cfg.printers.size() && i < MAX_PRINTERS; i++) {
    const String& id = s_cfg.printers[i].id;
    if (w.printer != "*" && w.printer != id) continue;
    if (!prnShown(s_prnHave[i] ? s_prn[i] : nullptr)) continue;
    if (!w.printing) return true;
    const PrnTrack* t = prnTrack(id);
    if (t && t->jobMs && (t->job || millis() - t->jobMs < (uint32_t)w.idleMin * 60000u)) return true;
  }
  return false;
}

// Printing for real: not paused, preparing or changing filament.
bool prnPrinting(const PrinterState* s) {
  return prnShown(s) && !strcmp(s->gcodeState, "RUNNING") && (s->layer || s->progress) &&
         !printerStageName(s->stage);
}

// Fonts by room; parts that cannot fit are hidden.
void fitPrinter(TileRt& r, int cw, int ch) {
  const TileDef& d = *r.def;
  switch (d.show) {
    case PS_AMS: {
      // Humidity and temperature go under the name only when they miss its row.
      const int group = textW(lv_label_get_text(r.icon), lv_obj_get_style_text_font(r.icon, LV_PART_MAIN)) +
                        textW(lv_label_get_text(r.sub), &deck_font_12) +
                        textW(lv_label_get_text(r.unit), &deck_font_12) + 9;
      const bool narrow = textW(lv_label_get_text(r.name), &deck_font_12) + 4 + group > cw;
      lv_obj_set_flex_flow(r.px[0], narrow ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
      lv_obj_set_flex_grow(r.name, narrow ? 0 : 1);
      lv_obj_set_width(r.name, narrow ? lv_pct(100) : 0);
      lv_obj_set_width(r.px[1], narrow ? lv_pct(100) : LV_SIZE_CONTENT);
      prnOneLine(r.name);
      const PrinterState* s = printerFor(d);
      const int slots = s && d.amsUnit <= s->amsCount ? constrain(s->ams[d.amsUnit - 1].slots, 1, PRN_AMS_SLOTS) : 4;
      const int header = LV_MAX(lineH(&deck_font_12), lineH(lv_obj_get_style_text_font(r.icon, LV_PART_MAIN))) + (narrow ? lineH(&deck_font_12) : 0);
      const int room = LV_MAX(1, ch - header - 4 - 2), lines = 2 * lineH(&deck_font_12) - 4 + 3;
      // More than four slots (AMS 3H) go in two staggered rows like the printer's own
      // screen, 2 4 6 8 over 1 3 5 7 9, when both rows have room; else one thin row.
      constexpr int gap = 4;
      const int rowH = (room - gap) / 2;
      const bool stagger = slots > 4 && rowH >= 34;
      // Width in card steps: the upper row sits half a step right of the lower one.
      const float span = LV_MAX((float)((slots + 1) / 2), slots / 2 + 0.5f);
      const int cardW = LV_MAX(1, stagger ? (int)((cw + gap) / span) - gap : (cw - gap * (slots - 1)) / slots);
      const bool labels = (stagger ? rowH >= lines + 6 + lineH(&deck_font_12) : room >= lines + 6) && cardW >= 30;
      lv_obj_set_layout(r.detail, stagger ? LV_LAYOUT_NONE : LV_LAYOUT_FLEX);
      bool resized = false;
      for (int i = 0; i < (int)lv_obj_get_child_count(r.detail); i++) {
        lv_obj_t* card = lv_obj_get_child(r.detail, i);
        resized |= lv_obj_get_style_width(card, LV_PART_MAIN) != cardW;
        if (stagger) {
          const bool top = i % 2;
          lv_obj_set_size(card, cardW, rowH);
          lv_obj_set_pos(card, i / 2 * (cardW + gap) + (top ? (cardW + gap) / 2 : 0), top ? 0 : rowH + gap);
        } else {
          lv_obj_set_pos(card, 0, 0);
          lv_obj_set_size(card, cardW, lv_pct(100));
        }
        lv_obj_t* text = lv_obj_get_child(card, 2);
        showObj(text, labels);
        prnOneLine(lv_obj_get_child(text, 0));
        showObj(lv_obj_get_child(card, 3), stagger);
        lv_obj_align(lv_obj_get_child(card, 4), LV_ALIGN_TOP_LEFT, stagger ? 5 + textW("8", &deck_font_12) + 3 : 4, 2);
      }
      // Names and contrast were picked for the old card size ("PLA Basic" vs "PLA").
      if (resized && r.prnKey) {
        lv_obj_update_layout(r.obj);
        r.prnKey = 0;
        applyPrinterToTile(r);
      }
      break;
    }
    case PS_SLOTS: {
      const PrinterState* s = printerFor(d);
      const int count = s ? LV_MIN(s->amsCount, PRN_AMS_UNITS) : 0;
      lv_obj_set_style_pad_column(r.detail, cw < 300 && count > 3 ? 4 : 8, 0);
      prnOneLine(r.sub);
      for (int u = 0; u < PRN_AMS_UNITS; u++) {
        lv_obj_t* group = lv_obj_get_child(r.detail, u);
        lv_obj_set_flex_grow(group, u >= count ? 40 : s->ams[u].slots == 1 ? 13 : 10 * s->ams[u].slots);
        lv_obj_set_style_pad_column(lv_obj_get_child(group, 0), cw < 300 ? 2 : 3, 0);
        showObj(lv_obj_get_child(group, 1), ch >= 48);
        prnOneLine(lv_obj_get_child(group, 1));
      }
      break;
    }
    case PS_SUMMARY: {
      const lv_font_t* f = ch >= 70 ? &deck_font_28 : &deck_font_20;
      const int room = cw - (lv_obj_has_flag(r.unit, LV_OBJ_FLAG_HIDDEN) ? 0 : textW(lv_label_get_text(r.unit), &deck_font_14) + 6);
      if (textW(lv_label_get_text(r.sub), f) > room) f = &deck_font_14;
      setFont(r.sub, f);
      showObj(r.px[1], cw >= 150);
      prnOneLine(r.name);
      prnOneLine(r.sub);
      break;
    }
    case PS_RING: {
      const bool row = ch < 48;  // half-height tiles: percent and time side by side
      const char *v = lv_label_get_text(r.sub), *u = lv_label_get_text(r.unit);
      lv_obj_set_flex_flow(r.obj, row ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
      lv_obj_set_style_pad_column(r.obj, 8, 0);
      const int in = cw - 4;  // clear of the ring
      const lv_font_t* f = valueFont(ch >= 110 ? &lv_font_montserrat_40 : ch >= 60 ? &deck_font_28 :
                                     ch >= 24 ? &deck_font_20 : &deck_font_14, v, in);
      if (!f) f = &deck_font_12;
      const lv_font_t* uf = valueFont(f == &lv_font_montserrat_40 ? &deck_font_20 : &deck_font_14, u, in);
      if (!uf) uf = &deck_font_12;
      setFont(r.sub, f);
      setFont(r.unit, uf);
      setFont(r.name, ch >= 110 ? &deck_font_14 : &deck_font_12);
      const int left = in - textW(v, f) - 8;
      showObj(r.unit, *u && (row ? textW(u, uf) <= left : ch >= lineH(f) + lineH(uf)));
      showObj(r.name, !row && ch >= lineH(f) + lineH(uf) + lineH(lv_obj_get_style_text_font(r.name, LV_PART_MAIN)));
      for (lv_obj_t* l : {r.name, r.sub, r.unit}) {
        lv_obj_set_width(l, row ? LV_SIZE_CONTENT : in);
        prnOneLine(l);
      }
      break;
    }
    case PS_HERO: {
      const bool wide = cw >= 300;
      showObj(r.sub, cw >= 200);
      showObj(r.unit, cw >= 200);
      showObj(r.px[1], wide);
      setFont(r.px[0], ch >= 70 && cw >= 200 ? &deck_font_28 : &deck_font_20);
      setFont(r.px[2], ch >= 70 ? &deck_font_20 : &deck_font_14);
      prnOneLine(r.sub);
      prnOneLine(r.px[1]);
      prnHeroFill(r);
      break;
    }
    case PS_NOZZLE:
    case PS_BED:
    case PS_CHAMBER:
    case PS_FAN:
    case PS_AMS_CLIMATE: {
      // Half-height tiles: name and reading share one row, the bar hugs the bottom edge.
      const bool row = ch < 48;
      lv_obj_t* top = lv_obj_get_parent(r.name);
      lv_obj_set_flex_flow(r.obj, row ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
      lv_obj_set_flex_align(r.obj, LV_FLEX_ALIGN_START, row ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                            row ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START);
      lv_obj_set_style_pad_column(r.obj, 6, 0);
      lv_obj_set_size(top, row ? 0 : lv_pct(100), LV_SIZE_CONTENT);
      // A tall tile's header sits at the top of its grown box; in a short one the
      // box is lower than the fan picture, which must overflow evenly.
      const bool roomy = !row && ch >= 70;
      lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                            roomy ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER);
      if (row) lv_obj_add_flag(r.viz, LV_OBJ_FLAG_FLOATING);
      else lv_obj_remove_flag(r.viz, LV_OBJ_FLAG_FLOATING);
      if (row) lv_obj_align(r.viz, LV_ALIGN_BOTTOM_MID, 0, 0);
      // 40 px reading when the widest one ("888°" + "/888") fits the tile.
      auto width = [](const char* s, const lv_font_t* f) {
        lv_point_t p;
        lv_text_get_size(&p, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        return (int)p.x;
      };
      bool big = !row && ch >= 100 &&
                 width("888\xC2\xB0", &lv_font_montserrat_40) + 3 + width("/888", &deck_font_20) <= cw;
      const lv_font_t* vf = big ? &lv_font_montserrat_40
                            : ch >= 70 && cw >= 86 ? &deck_font_28 : row && ch < 24 ? &deck_font_14 : &deck_font_20;
      const lv_font_t* uf = big ? &deck_font_20 : &deck_font_14;
      bool unitFits = true;
      if (d.show == PS_AMS_CLIMATE) {
        // Its texts vary ("38%", "3h 20m", "Not drying"): the largest font they fit,
        // else without the second reading.
        const char* v = lv_label_get_text(r.sub);
        const char* u = lv_label_get_text(r.unit);
        const int name = row ? width(lv_label_get_text(r.name), &deck_font_12) + 6 : 0;
        const lv_font_t* fonts[] = {&lv_font_montserrat_40, &deck_font_28, &deck_font_20, &deck_font_14};
        const bool allowed[] = {!row && ch >= 100, !row && ch >= 70, !row || ch >= 24, true};
        bool fit = false;
        for (int pass = 0; pass < 2 && !fit; pass++) {
          unitFits = pass == 0 && *u;
          for (int i = 0; i < 4 && !fit; i++) {
            vf = fonts[i];
            uf = i == 0 ? &deck_font_20 : &deck_font_14;
            fit = allowed[i] && name + width(v, vf) + (unitFits ? 3 + width(u, uf) : 0) <= cw;
          }
        }
        big = vf == &lv_font_montserrat_40;
      }
      setFont(r.sub, vf);
      setFont(r.unit, uf);
      lv_obj_set_style_pad_bottom(r.unit, big ? vf->base_line - uf->base_line : 4, 0);
      // The climate header goes by the tile's height: its readings often miss the 40 px font.
      const bool bigName = d.show == PS_AMS_CLIMATE ? !row && ch >= 100 : big;
      setFont(r.name, bigName ? &deck_font_20 : &deck_font_12);
      lv_obj_set_height(r.viz, big ? 6 : 3);
      lv_obj_set_style_radius(r.viz, big ? 3 : 1, LV_PART_MAIN);
      lv_obj_set_style_radius(r.viz, big ? 3 : 1, LV_PART_INDICATOR);
      lv_obj_set_style_margin_bottom(r.viz, roomy ? 4 : 0, 0);
      showObj(r.unit, unitFits && (row ? cw >= 140 : cw >= 86));
      prnOneLine(r.name);
      if (d.show == PS_FAN) prnFanFit(r, row ? LV_MIN(22, ch - 4) : big ? 32 : 22);
      if (d.show == PS_AMS_CLIMATE) {
        const int pic = row ? LV_MIN(18, ch - 4) : bigName ? 22 : 16;
        if (const lv_font_t* f = iconFont(bigName ? 20 : 14)) setFont(r.icon, f);
        prnFanFit(r, pic);
        // "Drying" beside the name, else under it when the tile is tall enough.
        const char* dry = lv_label_get_text(r.px[1]);
        const lv_font_t* df = bigName ? &deck_font_14 : &deck_font_12;
        setFont(r.px[1], df);
        const int lead = pic + 5;
        const bool beside = !row &&
                            lead + textW(lv_label_get_text(r.name), lv_obj_get_style_text_font(r.name, LV_PART_MAIN)) +
                                5 + textW(dry, df) <= cw;
        const bool below = *dry && !beside && bigName;
        lv_obj_set_flex_flow(top, below ? LV_FLEX_FLOW_ROW_WRAP : LV_FLEX_FLOW_ROW);
        if (below) lv_obj_add_flag(r.px[1], LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);
        else lv_obj_remove_flag(r.px[1], LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);
        lv_obj_set_style_margin_left(r.px[1], below ? lead : 0, 0);
        showObj(r.px[1], *dry && (beside || below));
      }
      if (row != r.besideName) {  // "Left" / "Left nozzle"
        r.besideName = row;
        r.prnKey = 0;
        applyPrinterToTile(r);
      }
      break;
    }
    case PS_FILAMENT: {
      const int c = LV_MIN(44, ch - 8);
      lv_obj_set_size(r.chip, c, c);
      prnFxFit(r, c);
      showObj(r.px[3], cw >= 180);
      setFont(r.sub, ch >= 64 ? &deck_font_20 : &deck_font_14);
      showObj(r.name, ch >= 56);
      prnOneLine(r.name);
      prnOneLine(r.sub);
      break;
    }
    case PS_LAYER:
    case PS_LIGHT: {
      // Too low for the stacked layout (half-height tiles): one row instead.
      const bool row = ch < 48;
      const bool changed = row != r.besideName;
      r.besideName = row;
      lv_obj_set_flex_flow(r.obj, row ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
      lv_obj_set_flex_align(r.obj, LV_FLEX_ALIGN_START, row ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                            row ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START);
      lv_obj_set_style_pad_column(r.obj, 6, 0);
      if (d.show == PS_LAYER) {
        showObj(r.chip, row);
        showObj(r.name, !row || !r.chip);
        if (r.chip) lv_obj_set_size(r.chip, LV_MIN(24, ch), LV_MIN(24, ch));
        lv_obj_set_width(r.name, row ? 0 : LV_SIZE_CONTENT);
        lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_DOTS);
        prnOneLine(r.name);
        setFont(r.sub, ch >= 64 || (row && ch >= 24) ? &deck_font_20 : &deck_font_14);
        lv_obj_set_width(r.unit, row ? LV_SIZE_CONTENT : lv_pct(100));
        prnOneLine(r.unit);
      } else {
        const int c = row ? LV_MIN(24, ch) : 30;
        lv_obj_set_size(r.chip, c, c);
        lv_obj_t* fill = lv_obj_get_child(r.obj, 1);
        showObj(fill, !row);
        lv_obj_set_flex_grow(r.name, row ? 1 : 0);
        lv_obj_set_width(r.name, row ? 0 : LV_SIZE_CONTENT);
        lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_DOTS);
        prnOneLine(r.name);
        showObj(r.sub, row || ch >= 64);
      }
      // The layer text differs per layout ("of 60 - Std" / "/60") and the row's depends on the width.
      if (changed || (row && d.show == PS_LAYER)) {
        r.prnKey = 0;
        applyPrinterToTile(r);
      }
      break;
    }
  }
}

String prnDuration(uint16_t min) {
  char b[16];
  if (min < 60) snprintf(b, sizeof(b), "%um", min);
  else if (min < 1440) snprintf(b, sizeof(b), min % 60 ? "%uh %um" : "%uh", min / 60, min % 60);
  else snprintf(b, sizeof(b), "%ud %uh", min / 1440, min % 1440 / 60);
  return b;
}

// "PLA Matte" -> "PLA M", "PLA Basic" -> "PLA": the material stays readable
// under a spool where the full name would be cut.
String prnShortType(const char* type) {
  const char* sp = strchr(type, ' ');
  if (!sp) return type;
  String base(type, sp - type), rest(sp + 1);
  const int cut = rest.indexOf(' ');
  if (cut > 0) rest = rest.substring(0, cut);
  if (rest == "Basic") return base;
  if (rest.length() <= 2) return base + " " + rest;  // "PC FR", "PLA CF"
  static const char* const kAbbr[][2] = {{"Matte", "M"}, {"Metal", "Mt"}, {"Silk", "S"}, {"Wood", "W"},
                                         {"Translucent", "T"}, {"Marble", "Mb"}, {"Galaxy", "G"},
                                         {"Sparkle", "Sp"}, {"Glow", "Gl"}, {"Tough", "T+"}, {"Aero", "A"}};
  for (const auto& a : kAbbr)
    if (rest == a[0]) return base + " " + a[1];
  return base + " " + rest.substring(0, 2);
}

String prnUnitName(uint8_t id, bool shortName = false) {
  if (id >= 128) {
    String n = shortName ? "HT" : "AMS HT";
    if (id > 128) n += (shortName ? "" : " ") + String(id - 127);
    return n;
  }
  if (id == 32) return shortName ? "3H" : "AMS 3H";  // the H3C's nine-slot unit
  if (id >= 26) return shortName ? "?" : "AMS";
  return (shortName ? String("") : String("AMS ")) + String((char)('A' + id));
}

// "AMS C, slot 4" for an ams[] index.
String prnSlotName(const PrinterState& s, uint8_t unit, uint8_t slot) {
  if (unit == 254) return tx(L_PRN_EXTERNAL_SPOOL);
  if (unit >= s.amsCount) return "";
  String n = prnUnitName(s.ams[unit].id);
  if (s.ams[unit].slots > 1) {
    char b[32];
    snprintf(b, sizeof(b), tx(L_PRN_SLOT), slot + 1);
    n += b;
  }
  return n;
}

const PrinterTray* prnTray(const PrinterState& s, uint8_t unit, uint8_t slot) {
  if (unit == 254) return s.extPresent ? &s.ext : nullptr;
  if (unit >= s.amsCount || slot >= PRN_AMS_SLOTS || !s.ams[unit].tray[slot].present) return nullptr;
  return &s.ams[unit].tray[slot];
}

// The running job feeds from this AMS slot (print.mapping).
bool prnInJob(const PrinterState& s, uint8_t unit, uint8_t slot) {
  if (unit >= s.amsCount || (strcmp(s.gcodeState, "RUNNING") && strcmp(s.gcodeState, "PAUSE") &&
                             strcmp(s.gcodeState, "PREPARE"))) return false;
  for (int i = 0; i < s.mapCount; i++)
    if ((s.map[i] >> 8) == s.ams[unit].id && (s.map[i] & 0xFF) == slot) return true;
  return false;
}

// A nozzle tile's nozzle: its own, or with "nozzle": "auto" the one printing.
uint8_t prnNozzle(const TileDef& d, const PrinterState& s) {
  if (!s.dualNozzle) return 0;
  return d.nozzle == 2 ? s.activeNozzle : d.nozzle;
}

// The AMS climate tile's unit index. Auto ("unit": 0): the unit drying (several take
// turns each minute), else the most humid one; -1 = none.
int prnClimateUnit(const TileDef& d, const PrinterState& s) {
  if (d.amsUnit) return d.amsUnit - 1;
  const int count = LV_MIN(s.amsCount, PRN_AMS_UNITS);
  auto hum = [&](int u) { return s.ams[u].humidity <= 100 ? (int)s.ams[u].humidity : -1; };
  int dry[PRN_AMS_UNITS], n = 0, pick = -1;
  for (int u = 0; u < count; u++) {
    if (!s.ams[u].present) continue;
    if (s.ams[u].dryRemainMin > 0) dry[n++] = u;
    if (pick < 0 || hum(u) > hum(pick)) pick = u;
  }
  return n ? dry[(millis() / 60000) % n] : pick;
}

// The shown job's energy, NAN when the record belongs to another job or meter.
float prnLastKwh(const String& id, const PrinterState& s) {
  const PrnTrack* t = prnTrack(id);
  const PrinterDef* def = printerDef(id);
  if (!t || !def || !t->energy.lastHash || t->energy.lastHash != prnJobHash(s, def->energy)) return NAN;
  return t->energy.last;
}

// "0.42 kWh  0.36 zl" for the hero after a job, "" when unknown.
String prnEnergyText(float kwh) {
  if (!isfinite(kwh)) return "";
  char b[40];
  if (printerSettings.kwhPrice > 0)
    snprintf(b, sizeof(b), "%.2f kWh  %.2f %s", kwh, kwh * printerSettings.kwhPrice, printerSettings.currency);
  else snprintf(b, sizeof(b), "%.2f kWh", kwh);
  return b;
}

// Hero fill level and colour.
void prnHeroSet(TileRt& r, int pct, uint32_t color) {
  const float frac = constrain(pct, 0, 100) / 100.0f;
  const lv_color_t c = lv_color_hex(color);
  if (frac == r.frac && lv_color_eq(lv_obj_get_style_bg_color(r.chip, LV_PART_MAIN), c)) return;
  r.frac = frac;
  lv_obj_set_style_bg_color(r.chip, c, 0);
  lv_obj_set_style_bg_color(r.icon, lv_color_lighten(c, LV_OPA_50), 0);
  lv_obj_set_style_shadow_color(r.icon, c, 0);
  prnHeroFill(r);
}

void prnBadge(TileRt& r, const char* text, uint32_t bg) {
  lv_label_set_text(r.name, text);
  lv_obj_set_style_bg_color(r.name, lv_color_hex(bg), 0);
}

// FNV-1a over what a printer tile shows.
struct PrnKey {
  uint32_t h = 2166136261u;
  void add(const void* p, size_t n) {
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t*)p)[i]) * 16777619u;
  }
  void add(int32_t v) { add(&v, sizeof(v)); }
  void add(const char* s) { add(s, strlen(s) + 1); }
  void add(float v) { add(isfinite(v) ? (int32_t)lroundf(v) : INT32_MIN); }
  void add(const PrinterTray& t) {
    add((int32_t)t.present);
    add((int32_t)t.rgb);
    add((int32_t)t.alpha);
    add(t.type);
    add((int32_t)t.remain);
  }
  // A unit's trays, without the humidity and temperature only its AMS tile shows.
  void addTrays(const PrinterAmsUnit& u) {
    add((int32_t)u.present);
    add((int32_t)u.id);
    add((int32_t)u.slots);
    for (const PrinterTray& t : u.tray) add(t);
  }
};

// Reports arrive about once a second and mostly repeat what a tile shows;
// re-applying them anyway repaints the whole page and stalls the hero's nozzle.
uint32_t prnTileKey(const TileRt& r, const PrinterState* s, bool online) {
  const TileDef& d = *r.def;
  PrnKey k;
  k.add((int32_t)online);
  k.add((int32_t)lv_obj_get_width(r.obj));
  k.add((int32_t)lv_obj_get_height(r.obj));
  if (d.show == PS_SUMMARY || d.show == PS_RING) k.add((int32_t)printerPowered(d.printer));
  if (!s) return k.h ? k.h : 1;
  k.add((int32_t)s->link);
  k.add(s->err);
  if (!online) return k.h ? k.h : 1;
  k.add(s->gcodeState);
  k.add((int32_t)s->activeUnit);
  k.add((int32_t)s->activeSlot);
  if (const PrinterTray* t = prnTray(*s, s->activeUnit, s->activeSlot)) k.add(*t);
  switch (d.show) {
    case PS_RING:
      k.add((int32_t)s->progress);
      k.add((int32_t)s->remainingMin);
      k.add((int32_t)s->stage);
      k.add((int32_t)(s->layer > 0));
      k.add((int32_t)printerAlert(*s).sev);
      k.add((int32_t)printerCanceled(*s));
      break;
    case PS_HERO:
    case PS_SUMMARY: {
      k.add(s->job);
      k.add((int32_t)s->progress);
      k.add((int32_t)s->remainingMin);
      k.add((int32_t)s->stage);
      k.add((int32_t)s->layer);
      k.add((int32_t)(time(nullptr) / 60));  // "done 16:23"
      k.add((int32_t)netSettings.use24h);
      {
        const PrinterAlert a = printerAlert(*s);
        const uint64_t key = a.key();
        k.add(&key, sizeof(key));
        k.add((int32_t)a.sev);
      }
      k.add((int32_t)printerCanceled(*s));
      k.add((int32_t)s->door);
      k.add((int32_t)s->hmsCount);
      k.add((int32_t)(printerSettings.errors | printerSettings.errorsAll << 1));
      k.add(prnLastKwh(d.printer, *s) * 1000);
      k.add((int32_t)lroundf(printerSettings.kwhPrice * 1000));
      k.add(printerSettings.currency);
      break;
    }
    // Each temperature tile its own reading: a heating nozzle must not redraw the others.
    case PS_NOZZLE: {
      const uint8_t n = prnNozzle(d, *s);
      k.add((int32_t)s->dualNozzle);
      k.add((int32_t)s->activeNozzle);
      k.add(s->nozzle[n]);
      k.add(s->nozzleTarget[n]);
      break;
    }
    case PS_BED:
      k.add(s->bed);
      k.add(s->bedTarget);
      break;
    case PS_CHAMBER:
      k.add(s->chamber);
      break;
    case PS_LAYER:
      k.add((int32_t)s->layer);
      k.add((int32_t)s->totalLayers);
      k.add((int32_t)s->speedLevel);
      break;
    case PS_LIGHT:
      k.add((int32_t)s->light);
      break;
    case PS_FAN:
      k.add((int32_t)s->fan[d.fan < PRN_FANS ? d.fan : 0]);
      k.add((int32_t)(s->fan[FAN_AUX_RIGHT] != PRN_FAN_NONE));  // "Aux" becomes "Left aux"
      break;
    case PS_AMS_CLIMATE: {
      const int u = prnClimateUnit(d, *s);
      k.add((int32_t)s->amsCount);
      k.add((int32_t)u);
      if (u >= 0 && u < s->amsCount && u < PRN_AMS_UNITS) {
        const PrinterAmsUnit& a = s->ams[u];
        k.add((int32_t)a.present);
        k.add((int32_t)a.id);
        k.add((int32_t)a.humidity);
        k.add(a.temp);
        k.add((int32_t)(a.dryRemainMin > 0));  // the "Drying" label
        if (d.dryView || d.amsView == AMS_VIEW_DRYING) {
          k.add((int32_t)a.dryRemainMin);
          k.add((int32_t)a.dryTotalMin);
          k.add((int32_t)a.dryTemp);
        }
      }
      break;
    }
    case PS_AMS:
    case PS_SLOTS:
    case PS_FILAMENT:
      k.add((int32_t)s->amsCount);
      // An AMS tile repaints for its own unit only: one unit's humidity
      // ticking must not redraw every AMS tile on the page.
      if (d.show == PS_AMS) {
        const int u = d.amsUnit - 1;
        if (u >= 0 && u < s->amsCount && u < PRN_AMS_UNITS) {
          k.addTrays(s->ams[u]);
          k.add((int32_t)s->ams[u].humidity);
          k.add(s->ams[u].temp);
          k.add((int32_t)(s->ams[u].dryRemainMin > 0));
          k.add((int32_t)s->ams[u].dryMask);
        }
      } else {
        for (int u = 0; u < s->amsCount && u < PRN_AMS_UNITS; u++) k.addTrays(s->ams[u]);
      }
      k.add((int32_t)s->mapCount);
      k.add(s->map, s->mapCount * sizeof(s->map[0]));
      if (d.show == PS_AMS) k.add((int32_t)lv_obj_get_height(r.detail));
      if (d.show == PS_FILAMENT) k.add((int32_t)prnPrinting(s));  // spool and head move only then
      break;
  }
  return k.h ? k.h : 1;
}

// What a printer is doing, for the summary and ring tiles.
struct PrnStatus {
  bool powered, running, paused, starting, done, failed, error;
  const char* stage;  // start-up stage or filament swap, null = none
  const char* text;
  uint32_t color;
};

static PrnStatus prnStatus(const TileDef& d, const PrinterState* s, bool online) {
  PrnStatus q = {};
  q.powered = printerPowered(d.printer) && !(s && s->link == PRN_ABSENT);
  const bool live = q.powered && online;
  const String st = live ? String(s->gcodeState) : "";
  const PrinterAlert alert = live ? printerAlert(*s) : PrinterAlert{};
  const bool canceled = live && printerCanceled(*s);
  q.running = st == "RUNNING" || st == "PREPARE" || st == "SLICING";
  q.paused = st == "PAUSE";
  q.starting = q.running && !s->layer && !s->progress;
  q.done = st == "FINISH";
  q.failed = st == "FAILED" && !canceled;
  q.error = alert.sev;
  q.stage = q.running ? printerStageName(s->stage) : nullptr;
  q.text = tx(!q.powered ? L_OFF : !online ? L_CONNECTING : alert.sev ? L_ERROR : q.paused ? L_PAUSED :
              q.running ? (q.starting || st != "RUNNING" ? L_PRN_PREPARING : L_PRN_PRINTING) :
              q.done ? L_PRN_DONE : canceled ? L_PRN_CANCELED : q.failed ? L_PRN_FAILED :
              st == "IDLE" ? L_PRN_READY : L_CONNECTING);
  q.color = !live ? 0x9AA3B2 : alert.sev ? hmsSeverityColor(alert.sev) : q.paused ? C_PRN_HEAT :
            q.running ? C_PRN_OK : q.failed ? C_CRIT : st == "IDLE" || q.done ? C_PRN_BLUE : 0x9AA3B2;
  return q;
}

void applyPrinterToTile(TileRt& r) {
  const TileDef& d = *r.def;
  if (d.type != TILE_PRINTER) return;
  const PrinterState* s = printerFor(d);
  const bool online = prnShown(s);
  const uint32_t key = prnTileKey(r, s, online);
  if (key == r.prnKey) return;
  r.prnKey = key;
  lv_opa_t opa = online || d.show == PS_HERO ? LV_OPA_COVER : LV_OPA_50;
  char b[64];
  switch (d.show) {
    case PS_AMS: {
      const int u = d.amsUnit - 1;
      const PrinterAmsUnit* ams = online && u < s->amsCount && s->ams[u].present ? &s->ams[u] : nullptr;
      // Online without this unit: say so, the tile can be removed.
      const bool missing = !ams && online && u >= s->amsCount;
      if (missing) snprintf(b, sizeof(b), tx(L_PRN_NO_AMS), (unsigned)d.amsUnit);
      lv_label_set_text(r.name, ams ? prnUnitName(ams->id).c_str() : missing ? b : "AMS");
      showObj(r.detail, ams);
      showObj(r.icon, ams);
      showObj(r.unit, ams);
      if (!ams) {
        lv_label_set_text(r.sub, missing ? "" : "--");
        lv_obj_set_style_text_color(r.sub, lv_color_hex(C_TEXT), 0);
        opa = LV_OPA_50;
        break;
      }
      if (ams->humidity <= 100) snprintf(b, sizeof(b), "%u%%", ams->humidity);
      else strcpy(b, "--");
      lv_label_set_text(r.sub, b);
      const uint32_t humidityColor = ams->humidity <= 100 && ams->humidity >= 40 ? C_PRN_HEAT : C_TEXT;
      lv_obj_set_style_text_color(r.sub, lv_color_hex(humidityColor), 0);
      // While the unit dries the humidity icon becomes an orange heat mark.
      const bool drying = ams->dryRemainMin > 0;
      const uint32_t iconCp = iconCodepoint(drying ? "mdi:heat-wave" : "mdi:water-percent");
      if (iconCp && lv_obj_get_style_text_font(r.icon, LV_PART_MAIN) != &deck_font_12) {
        char g[5];
        iconUtf8(iconCp, g);
        lv_label_set_text(r.icon, g);
      }
      lv_obj_set_style_text_color(r.icon, lv_color_hex(drying ? C_PRN_HEAT : humidityColor), 0);
      if (isfinite(ams->temp)) snprintf(b, sizeof(b), "%.0f\xC2\xB0", ams->temp);
      else strcpy(b, "--");
      lv_label_set_text(r.unit, b);
      // Card height before the first layout: the tile's room under the header.
      int cardH = lv_obj_get_height(r.detail);
      if (cardH <= 0) cardH = lv_obj_get_content_height(r.obj) - lineH(&deck_font_12) - 4;
      const int textH = 2 * lineH(&deck_font_12) - 4 + 3;
      while ((int)lv_obj_get_child_count(r.detail) < ams->slots) prnAmsCard(r.detail);
      for (int i = 0; i < (int)lv_obj_get_child_count(r.detail); i++) {
        lv_obj_t* card = lv_obj_get_child(r.detail, i);
        showObj(card, i < ams->slots);
        if (i >= ams->slots) continue;
        lv_label_set_text_fmt(lv_obj_get_child(card, 3), "%d", i + 1);
        showObj(lv_obj_get_child(card, 4), drying && (ams->dryMask >> i & 1) && *lv_label_get_text(lv_obj_get_child(card, 4)));
        if (lv_obj_get_height(card) > 0) cardH = lv_obj_get_height(card);  // staggered rows are lower
        lv_obj_t* level = lv_obj_get_child(card, 0);
        lv_obj_t* dot = lv_obj_get_child(card, 1);
        lv_obj_t* text = lv_obj_get_child(card, 2);
        lv_obj_t* type = lv_obj_get_child(text, 0);
        lv_obj_t* remain = lv_obj_get_child(text, 1);
        const PrinterTray& tray = ams->tray[i];
        const bool low = tray.present && tray.remain >= 0 && tray.remain <= 10;
        const bool active = tray.present && s->activeUnit == u && s->activeSlot == i;
        // Unknown level (no RFID): the whole card, at a lighter fill.
        const int pct = !tray.present ? 0 : tray.remain < 0 ? 100 : tray.remain;
        const lv_color_t c = lv_color_hex(tray.rgb);
        lv_obj_set_style_bg_color(card, tray.present ? c : lv_color_hex(C_TEXT), 0);
        lv_obj_set_style_bg_opa(card, tray.present ? LV_OPA_30 : LV_OPA_10, 0);
        // Daylight keeps a hairline, or a white filament vanishes on the white tile.
        lv_obj_set_style_border_width(card, active ? 2 : s_theme == THEME_DAYLIGHT ? 1 : 0, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(active ? C_TEXT : C_TILE_LINE), 0);
        showObj(level, pct > 0);
        lv_obj_set_size(level, lv_pct(100), lv_pct(pct));
        lv_obj_set_style_bg_color(level, c, 0);
        lv_obj_set_style_bg_opa(level, tray.remain < 0 || tray.alpha < 128 ? LV_OPA_60 : LV_OPA_COVER, 0);
        // Text on the level takes the filament's contrast, else the theme's.
        const uint32_t lum = ((tray.rgb >> 16 & 0xFF) * 299 + (tray.rgb >> 8 & 0xFF) * 587 + (tray.rgb & 0xFF) * 114) / 1000;
        const uint32_t onFill = lum > 150 ? 0x1A1A1A : 0xFFFFFF;
        const uint32_t ink = pct > 0 && cardH * pct / 100 >= textH ? onFill : C_TEXT;
        lv_obj_set_style_text_color(text, lv_color_hex(ink), 0);
        showObj(dot, tray.present && prnInJob(*s, u, i));
        lv_obj_set_style_bg_color(dot, lv_color_hex(pct >= 90 ? onFill : C_TEXT), 0);
        const bool numOnFill = pct > 0 && cardH * pct / 100 >= cardH - 4;  // the level reaches the number
        lv_obj_set_style_text_color(lv_obj_get_child(card, 3), lv_color_hex(numOnFill ? onFill : C_TEXT), 0);
        const int room = lv_obj_get_width(text) - 8;
        const lv_font_t* tf = lv_obj_get_style_text_font(type, LV_PART_MAIN);
        String name = tray.type;
        if (room > 0 && textW(name.c_str(), tf) > room) name = prnShortType(tray.type);
        if (room > 0 && textW(name.c_str(), tf) > room && name.indexOf(' ') > 0) name = name.substring(0, name.indexOf(' '));
        lv_label_set_text(type, !tray.present ? tx(L_PRN_EMPTY) : name.c_str());
        lv_obj_set_style_text_opa(type, tray.present ? LV_OPA_COVER : LV_OPA_70, 0);
        if (!tray.present) b[0] = 0;
        else if (tray.remain < 0) strcpy(b, "?");
        else snprintf(b, sizeof(b), "%d%%", tray.remain);
        lv_label_set_text(remain, b);
        lv_obj_set_style_text_color(remain, lv_color_hex(low && ink == C_TEXT ? C_CRIT : ink), 0);
      }
      break;
    }
    case PS_SLOTS: {
      const PrinterTray* active = online ? prnTray(*s, s->activeUnit, s->activeSlot) : nullptr;
      showObj(r.chip, active);
      String feeding = online ? tx(L_PRN_NOT_FEEDING) : "--";
      if (active) {
        lv_obj_set_style_bg_color(r.chip, lv_color_hex(active->rgb), 0);
        lv_obj_set_style_bg_opa(r.chip, active->alpha < 128 ? LV_OPA_50 : LV_OPA_COVER, 0);
        feeding = s->activeUnit == 254 ? String(tx(L_PRN_EXTERNAL)) : prnUnitName(s->ams[s->activeUnit].id, true);
        if (s->activeUnit < s->amsCount && s->ams[s->activeUnit].slots > 1)
          feeding += (feeding.length() > 1 ? " " : "") + String(s->activeSlot + 1);  // "B2", "3H 7"
        feeding += " " + String(active->type);
      }
      lv_label_set_text(r.sub, feeding.c_str());
      int count = 0;
      for (int u = 0; u < PRN_AMS_UNITS; u++) {
        lv_obj_t* group = lv_obj_get_child(r.detail, u);
        const PrinterAmsUnit* ams = online && u < s->amsCount && s->ams[u].present ? &s->ams[u] : nullptr;
        showObj(group, ams && ams->slots);
        if (!ams) continue;
        lv_label_set_text(lv_obj_get_child(group, 1), prnUnitName(ams->id, true).c_str());
        lv_obj_t* row = lv_obj_get_child(group, 0);
        while ((int)lv_obj_get_child_count(row) < ams->slots) prnSlotBar(row);
        for (int i = 0; i < (int)lv_obj_get_child_count(row); i++) {
          lv_obj_t* bar = lv_obj_get_child(row, i);
          showObj(bar, i < ams->slots);
          if (i >= ams->slots) continue;
          count++;
          const PrinterTray& tray = ams->tray[i];
          const bool low = tray.present && tray.remain >= 0 && tray.remain <= 10;
          const bool feeding = tray.present && s->activeUnit == u && s->activeSlot == i;
          lv_obj_set_style_bg_color(bar, lv_color_hex(tray.rgb), 0);
          lv_obj_set_style_bg_opa(bar, !tray.present ? LV_OPA_TRANSP : tray.alpha < 128 ? LV_OPA_50 : LV_OPA_COVER, 0);
          lv_obj_set_style_border_width(bar, low || feeding ? 2 : 1, 0);
          lv_obj_set_style_border_color(bar, low ? lv_color_hex(C_CRIT) : lv_color_white(), 0);
          lv_obj_set_style_border_opa(bar, low || feeding ? LV_OPA_COVER : (lv_opa_t)(255 * 28 / 100), 0);
        }
      }
      snprintf(b, sizeof(b), "%d slots", count);
      lv_label_set_text(r.unit, online ? b : "--");
      break;
    }
    case PS_SUMMARY: {
      const PrnStatus q = prnStatus(d, s, online);
      lv_label_set_text(r.px[1], q.text);
      lv_obj_set_style_bg_color(r.px[0], lv_color_hex(q.color), 0);
      const PrinterTray* tray = q.running ? prnTray(*s, s->activeUnit, s->activeSlot) : nullptr;
      showObj(r.px[2], tray);
      if (tray) {
        lv_obj_set_style_bg_color(r.px[2], lv_color_hex(tray->rgb), 0);
        lv_obj_set_style_bg_opa(r.px[2], tray->alpha < 128 ? LV_OPA_50 : LV_OPA_COVER, 0);
      }
      const bool progress = q.running || q.paused;
      if (q.running && (q.stage || q.starting)) lv_label_set_text(r.sub, q.stage ? q.stage : tx(L_PRN_STARTING));
      else if (progress) {
        snprintf(b, sizeof(b), "%u%%", s->progress);
        lv_label_set_text(r.sub, b);
      } else lv_label_set_text(r.sub, q.text);
      showObj(r.unit, progress && !q.stage && !q.starting);
      lv_label_set_text(r.unit, progress ? prnDuration(s->remainingMin).c_str() : "");
      showObj(r.viz, progress);
      lv_bar_set_value(r.viz, progress ? s->progress : 0, LV_ANIM_OFF);
      opa = q.powered ? LV_OPA_COVER : LV_OPA_60;
      break;
    }
    case PS_RING: {
      const PrnStatus q = prnStatus(d, s, online);
      const bool busy = q.running || q.paused;
      if (busy && !q.starting) snprintf(b, sizeof(b), "%u%%", s->progress);
      lv_label_set_text(r.sub, busy && !q.starting ? b : q.text);
      lv_label_set_text(r.unit, !busy || q.starting ? "" : q.error || q.paused ? q.text : q.stage ? q.stage :
                                prnDuration(s->remainingMin).c_str());
      const uint32_t rgb = q.error || q.failed ? C_CRIT : q.paused ? C_PRN_HEAT : d.hasRingColor ? d.ringColor : C_PRN_OK;
      float frac = q.done ? 1 : busy || q.failed ? s->progress / 100.0f : 0;
      if ((q.error || q.failed) && frac <= 0) frac = 1;  // nothing printed: all of it red
      progressSet(r, frac, rgb);
      opa = q.powered ? LV_OPA_COVER : LV_OPA_60;
      break;
    }
    case PS_HERO: {
      {
        // The nozzle carries the filament being printed; a light ring and glow
        // keep a black one visible.
        const PrinterTray* tray = online ? prnTray(*s, s->activeUnit, s->activeSlot) : nullptr;
        prnDotSet(r, tray ? tray->rgb : 0xFFE2B0);
      }
      const String st = online ? String(s->gcodeState) : "";
      const bool running = st == "RUNNING" || st == "PREPARE" || st == "SLICING";
      const bool paused = st == "PAUSE";
      if (!online) {
        prnBadge(r, tx(s && s->link == PRN_ABSENT ? L_PRN_B_OFF : s && s->link == PRN_FAILED ? L_PRN_B_OFFLINE : L_PRN_B_CONNECTING), 0x9AA3B2);
        showObj(r.px[3], false);
        lv_obj_remove_flag(r.obj, LV_OBJ_FLAG_CLICKABLE);
        lv_label_set_text(r.sub, s && s->link == PRN_FAILED ? s->err : "");
        lv_label_set_text(r.px[0], "--");
        lv_label_set_text(r.px[1], "");
        lv_label_set_text(r.px[2], "");
        prnHeroSet(r, 0, C_PRN_BLUE);
        break;
      }
      // RUNNING also covers the start-up stages (leveling, heating) and filament swaps.
      const char* stage = running ? printerStageName(s->stage) : nullptr;
      const bool starting = running && !s->layer && !s->progress;
      if (running && (stage || starting)) {
        prnBadge(r, tx(starting ? L_PRN_B_PREPARING : L_PRN_B_PRINTING), C_PRN_OK);
        lv_label_set_text(r.sub, s->job);
        lv_label_set_text(r.px[0], stage ? stage : tx(L_PRN_STARTING));
        lv_label_set_text(r.px[1], "");
        snprintf(b, sizeof(b), "%u%%", s->progress);
        lv_label_set_text(r.px[2], starting ? "" : b);
        prnHeroSet(r, s->progress, C_PRN_OK);
      } else if (running || paused) {
        prnBadge(r, tx(paused ? L_PRN_B_PAUSED : st == "RUNNING" ? L_PRN_B_PRINTING : L_PRN_B_PREPARING),
                 paused ? C_PRN_HEAT : C_PRN_OK);
        lv_label_set_text(r.sub, s->job);
        lv_label_set_text(r.px[0], prnDuration(s->remainingMin).c_str());
        const time_t now = time(nullptr);
        b[0] = 0;
        if (now > 1609459200) {
          const time_t eta = now + (time_t)s->remainingMin * 60;
          struct tm lt, today;
          localtime_r(&eta, &lt);
          localtime_r(&now, &today);
          char day[32] = "";  // "Tue 3 Nov " when it ends on another day
          if (lt.tm_yday != today.tm_yday || lt.tm_year != today.tm_year) {
            langFormatDate(day, sizeof(day) - 1, lt, false);
            strcat(day, " ");
          }
          if (netSettings.use24h) snprintf(b, sizeof(b), "%s %s%02d:%02d", tx(L_PRN_ETA), day, lt.tm_hour, lt.tm_min);
          else snprintf(b, sizeof(b), "%s %s%d:%02d %s", tx(L_PRN_ETA), day, (lt.tm_hour + 11) % 12 + 1, lt.tm_min, lt.tm_hour < 12 ? "AM" : "PM");
        }
        lv_label_set_text(r.px[1], b);
        snprintf(b, sizeof(b), "%u%%", s->progress);
        lv_label_set_text(r.px[2], b);
        prnHeroSet(r, s->progress, paused ? C_PRN_HEAT : C_PRN_OK);
      } else {
        const bool done = st == "FINISH", failed = st == "FAILED", canceled = printerCanceled(*s);
        prnBadge(r, tx(done ? L_PRN_B_DONE : canceled ? L_PRN_B_CANCELED : failed ? L_PRN_B_FAILED : L_PRN_B_READY),
                 done ? C_PRN_BLUE : failed && !canceled ? C_CRIT : 0x9AA3B2);
        lv_label_set_text(r.sub, done || failed ? s->job : "");
        lv_label_set_text(r.px[0], tx(done ? L_PRN_FINISHED : canceled ? L_PRN_CANCELED : failed ? L_PRN_STOPPED : L_PRN_READY));
        lv_label_set_text(r.px[1], done || failed ? prnEnergyText(prnLastKwh(d.printer, *s)).c_str() : "");
        lv_label_set_text(r.px[2], done ? "100%" : "");
        prnHeroSet(r, done ? 100 : 0, C_PRN_BLUE);
      }
      // An error takes the badge and the job line; the tile opens the list.
      const PrinterAlert alert = printerAlert(*s);
      if (alert.sev) {
        prnBadge(r, tx(L_PRN_B_ERROR), hmsSeverityColor(alert.sev));
        lv_label_set_text(r.sub, printerAlertText(alert).c_str());
      }
      showObj(r.px[3], s->door == 1);
      if (printerSettings.errors && (s->hmsCount || alert.sev)) lv_obj_add_flag(r.obj, LV_OBJ_FLAG_CLICKABLE);
      else lv_obj_remove_flag(r.obj, LV_OBJ_FLAG_CLICKABLE);
      break;
    }
    case PS_NOZZLE:
    case PS_BED:
    case PS_CHAMBER: {
      float now = NAN, target = NAN;
      const char* label = tx(d.show == PS_BED ? L_PRN_BED : d.show == PS_CHAMBER ? L_PRN_CHAMBER : L_PRN_NOZZLE);
      bool active = false;
      if (s && d.show == PS_NOZZLE) {
        const uint8_t n = prnNozzle(d, *s);
        now = s->nozzle[n];
        target = s->nozzleTarget[n];
        if (s->dualNozzle) {
          label = tx(r.besideName ? (n ? L_PRN_LEFT : L_PRN_RIGHT) : n ? L_PRN_LEFT_NOZZLE : L_PRN_RIGHT_NOZZLE);
          active = online && d.nozzle != 2 && s->activeNozzle == n;  // auto shows only the active one
        }
      } else if (s && d.show == PS_BED) {
        now = s->bed;
        target = s->bedTarget;
      } else if (s) now = s->chamber;
      lv_label_set_text(r.name, label);
      showObj(r.px[0], active);
      const bool heating = online && isfinite(target) && target > 0;
      if (heating) snprintf(b, sizeof(b), "/%.0f", target);
      else b[0] = 0;
      lv_label_set_text(r.unit, b);
      const bool warm = heating && !(isfinite(now) && now > target + 2);
      const uint32_t c = warm ? C_PRN_HEAT : C_TEXT;
      const float scale = heating ? target : d.show == PS_NOZZLE ? 300 : d.show == PS_BED ? 110 : 65;
      if (d.show == PS_NOZZLE && d.nozzle == 2 && s && r.prnNozzle != prnNozzle(d, *s) + 1) {
        if (r.prnNozzle) prnTempJump(r);  // the other nozzle's reading, not a cool-down
        r.prnNozzle = prnNozzle(d, *s) + 1;
      }
      if (r.pfx) {
        prnTempSet(r, online && isfinite(now) ? now : NAN, heating ? target : NAN, scale, c);
        break;
      }
      if (online && isfinite(now)) snprintf(b, sizeof(b), "%.0f\xC2\xB0", now);
      else strcpy(b, "--");
      lv_label_set_text(r.sub, b);
      lv_obj_set_style_text_color(r.sub, lv_color_hex(c), 0);
      lv_obj_set_style_bg_color(r.viz, lv_color_hex(c), LV_PART_INDICATOR);
      lv_bar_set_value(r.viz, online && isfinite(now) ? (int32_t)constrain(now * 100 / scale, 0.0f, 100.0f) : 0, LV_ANIM_OFF);
      break;
    }
    case PS_FAN: {
      static const LangKey kName[] = {L_PRN_FAN_PART, L_PRN_FAN_AUX, L_PRN_FAN_CHAMBER,
                                      L_PRN_FAN_HEATBREAK, L_PRN_FAN_EXHAUST, L_PRN_FAN_AUX_RIGHT};
      const uint8_t f = d.fan < PRN_FANS ? d.fan : 0;
      const uint8_t v = s ? s->fan[f] : PRN_FAN_NONE;
      const bool known = online && v <= 100;
      const bool twoAux = s && f == FAN_AUX && s->fan[FAN_AUX_RIGHT] != PRN_FAN_NONE;
      lv_label_set_text(r.name, tx(twoAux ? L_PRN_FAN_AUX_LEFT : kName[f]));
      showObj(r.px[0], false);
      lv_label_set_text(r.unit, "");
      if (known) snprintf(b, sizeof(b), "%u%%", v);
      else strcpy(b, "--");
      lv_label_set_text(r.sub, b);
      lv_obj_set_style_text_color(r.sub, lv_color_hex(C_TEXT), 0);
      lv_obj_set_style_bg_color(r.viz, lv_color_hex(C_PRN_BLUE), LV_PART_INDICATOR);
      lv_bar_set_value(r.viz, known ? v : 0, LV_ANIM_OFF);
      const bool turning = known && v > 0;
      prnFanSet(r, known ? v : 0, turning ? C_PRN_BLUE : C_TEXT, turning ? LV_OPA_COVER : LV_OPA_60);
      if (!known) opa = LV_OPA_50;
      break;
    }
    case PS_AMS_CLIMATE: {
      const int u = online ? prnClimateUnit(d, *s) : -1;
      const PrinterAmsUnit* ams = u >= 0 && u < s->amsCount && s->ams[u].present ? &s->ams[u] : nullptr;
      const bool missing = !ams && online && d.amsUnit && u >= s->amsCount;
      if (missing) snprintf(b, sizeof(b), tx(L_PRN_NO_AMS), (unsigned)d.amsUnit);
      lv_label_set_text(r.name, ams ? prnUnitName(ams->id).c_str() : missing ? b : "AMS");
      showObj(r.px[0], false);
      const bool drying = ams && ams->dryRemainMin > 0;
      const AmsView view = drying && d.dryView ? AMS_VIEW_DRYING : d.amsView;
      char hum[8] = "--", temp[8] = "--";
      if (ams && ams->humidity <= 100) snprintf(hum, sizeof(hum), "%u%%", ams->humidity);
      if (ams && isfinite(ams->temp)) snprintf(temp, sizeof(temp), "%.0f\xC2\xB0", ams->temp);
      const bool damp = ams && ams->humidity <= 100 && ams->humidity >= 40;  // as the AMS tile
      // Drying shows in every view: the heat icon replaces the humidity or temperature one.
      const char* icon = drying || view == AMS_VIEW_DRYING ? "mdi:heat-wave" : view == AMS_VIEW_TEMP ? "mdi:thermometer" : "mdi:water-percent";
      const uint32_t cp = iconCodepoint(icon);
      const bool bigIcon = lv_obj_get_style_text_font(r.name, LV_PART_MAIN) == &deck_font_20;
      const lv_font_t* iconF = cp ? iconFont(bigIcon ? 20 : 14) : nullptr;
      if (iconF) {
        char g[5];
        iconUtf8(cp, g);
        setFont(r.icon, iconF);
        lv_label_set_text(r.icon, g);
      }
      const bool waves = prnDrySet(r, view == AMS_VIEW_DRYING && drying, C_PRN_HEAT);
      showObj(r.icon, iconF && !waves);
      lv_label_set_text(r.px[1], drying ? tx(L_PRN_DRYING) : "");
      uint32_t ink = C_TEXT, bar = C_PRN_BLUE;
      int level = -1;  // bar %, -1 = no bar
      if (!ams) {
        lv_label_set_text(r.sub, missing ? "" : "--");
        lv_label_set_text(r.unit, "");
        opa = LV_OPA_50;
      } else if (view == AMS_VIEW_DRYING && !drying) {
        lv_label_set_text(r.sub, tx(L_PRN_NOT_DRYING));
        lv_label_set_text(r.unit, hum);
        opa = LV_OPA_50;
      } else if (view == AMS_VIEW_DRYING) {
        lv_label_set_text(r.sub, prnDuration(ams->dryRemainMin).c_str());
        if (ams->dryTemp) snprintf(b, sizeof(b), "%u\xC2\xB0", ams->dryTemp);
        lv_label_set_text(r.unit, ams->dryTemp ? b : temp);
        ink = bar = C_PRN_HEAT;
        const uint16_t total = ams->dryTotalMin;
        if (total >= ams->dryRemainMin && total) level = (total - ams->dryRemainMin) * 100 / total;
      } else if (view == AMS_VIEW_TEMP) {
        lv_label_set_text(r.sub, temp);
        lv_label_set_text(r.unit, hum);
      } else {
        lv_label_set_text(r.sub, hum);
        lv_label_set_text(r.unit, temp);
        if (damp) ink = bar = C_PRN_HEAT;
        if (ams->humidity <= 100) level = ams->humidity;
      }
      lv_obj_set_style_text_color(r.sub, lv_color_hex(ink), 0);
      lv_obj_set_style_text_color(r.icon, lv_color_hex(drying ? C_PRN_HEAT : ink), 0);
      lv_obj_set_style_bg_color(r.viz, lv_color_hex(bar), LV_PART_INDICATOR);
      showObj(r.viz, level >= 0);
      lv_bar_set_value(r.viz, level > 0 ? level : 0, LV_ANIM_OFF);
      break;
    }
    case PS_FILAMENT: {
      const PrinterTray* t = online ? prnTray(*s, s->activeUnit, s->activeSlot) : nullptr;
      if (t) {
        lv_obj_set_style_bg_color(r.chip, lv_color_hex(t->rgb), 0);
        lv_obj_set_style_bg_opa(r.chip, t->alpha < 128 ? LV_OPA_50 : LV_OPA_COVER, 0);
        const bool wide = lv_obj_get_content_width(r.obj) >= 300;
        const String slot = prnSlotName(*s, s->activeUnit, s->activeSlot);
        char from[96];
        snprintf(from, sizeof(from), tx(L_PRN_FEEDING_FROM), slot.c_str());
        lv_label_set_text(r.name, wide ? from : slot.c_str());
        lv_label_set_text(r.sub, t->type);
        showObj(r.viz, t->remain >= 0);
        lv_bar_set_value(r.viz, t->remain >= 0 ? t->remain : 0, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(r.viz, lv_color_hex(t->rgb), LV_PART_INDICATOR);
      } else {
        lv_obj_set_style_bg_color(r.chip, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(r.chip, LV_OPA_10, 0);
        snprintf(b, sizeof(b), tx(online && s->amsCount == 1 ? L_PRN_AMS_UNIT : L_PRN_AMS_UNITS), online ? s->amsCount : 0);
        lv_label_set_text(r.name, online ? b : "");
        lv_label_set_text(r.sub, online ? tx(L_PRN_NOT_FEEDING) : "--");
        showObj(r.viz, false);
      }
      // Up to three other filaments the job uses, in slicer order.
      int shown = 0;
      for (int i = 0; online && i < s->mapCount && shown < 3; i++) {
        const uint8_t raw = s->map[i] >> 8, slot = s->map[i] & 0xFF;
        uint8_t unit = 255;
        for (uint8_t u = 0; u < s->amsCount; u++)
          if (s->ams[u].id == raw) unit = u;
        if (unit == s->activeUnit && slot == s->activeSlot) continue;
        const PrinterTray* n = prnTray(*s, unit, slot);
        if (!n) continue;
        lv_obj_set_style_bg_color(r.px[shown], lv_color_hex(n->rgb), 0);
        showObj(r.px[shown++], true);
      }
      for (int i = shown; i < 3; i++) showObj(r.px[i], false);
      const bool feeding = t && (!strcmp(s->gcodeState, "RUNNING") || !strcmp(s->gcodeState, "PAUSE"));
      prnFilamentSet(r, t, t ? t->rgb : 0, t && t->alpha < 128, feeding, t && prnPrinting(s),
                     t ? t->type : online ? tx(L_PRN_NOT_FEEDING) : "--");
      break;
    }
    case PS_LAYER: {
      if (online && s->totalLayers) {
        snprintf(b, sizeof(b), "%u", s->layer);
        lv_label_set_text(r.sub, b);
        static const LangKey kSpeed[] = {L_PRN_STANDARD, L_PRN_SILENT, L_PRN_STANDARD, L_PRN_SPORT, L_PRN_LUDICROUS};
        if (r.besideName) {
          // Four-digit counts: the total goes before the current layer is cut.
          char c[8];
          snprintf(c, sizeof(c), "%u", s->layer);
          snprintf(b, sizeof(b), "/%u", s->totalLayers);
          const int lead = r.chip ? lv_obj_get_style_width(r.chip, LV_PART_MAIN) : textW(tx(L_PRN_LAYER), &deck_font_12);
          const int need = lead + textW(c, lv_obj_get_style_text_font(r.sub, LV_PART_MAIN)) + textW(b, &deck_font_12) + 12;
          if (need > lv_obj_get_content_width(r.obj)) b[0] = 0;
        } else {
          const int n = snprintf(b, sizeof(b), tx(L_PRN_LAYER_OF), s->totalLayers);
          if (s->speedLevel && s->speedLevel < 5 && n > 0 && n < (int)sizeof(b))
            snprintf(b + n, sizeof(b) - n, " - %s", tx(kSpeed[s->speedLevel]));
        }
        lv_label_set_text(r.unit, b);
      } else {
        lv_label_set_text(r.sub, "--");
        lv_label_set_text(r.unit, "");
      }
      break;
    }
    case PS_LIGHT: {
      const bool on = online && s->light == 1;
      setTileOn(r, on);
      lv_label_set_text(r.sub, !online ? "--" : s->light < 0 ? tx(L_UNKNOWN) : tx(on ? L_ON : L_OFF));
      break;
    }
  }
  if (d.show == PS_AMS || d.show == PS_SLOTS || d.show == PS_SUMMARY || d.show == PS_RING || d.show == PS_AMS_CLIMATE)
    fitPrinter(r, lv_obj_get_content_width(r.obj), lv_obj_get_content_height(r.obj));
  lv_obj_set_style_opa(r.obj, opa, 0);
  markPageStale(r.page);
}

String prnPageId(const String& id);

void printerTap(TileRt& r) {
  const TileDef& d = *r.def;
  r.prnKey = 0;  // the optimistic state below must not hide the next report
  if (d.show == PS_SUMMARY || d.show == PS_RING) {
    const String pid = prnPageId(d.printer);
    if (pid.length()) goToPage(pid);
    return;
  }
  if (d.show == PS_HERO) {
    const PrinterState* s = printerFor(d);
    if (!prnShown(s) || !printerSettings.errors ||
        (!s->hmsCount && (!s->printError || printErrorIsCancel(s->printError))))
      return;
    const PrinterDef* p = printerDef(d.printer);
    openPrinterErrors(p ? p->name : d.printer, *s);
    return;
  }
  if (d.show != PS_LIGHT) return;
  const PrinterState* s = printerFor(d);
  if (!s || s->link != PRN_ONLINE || !printerLight(d.printer, s->light != 1)) {
    deckToastShow(tx(L_T_PRN_NOT_CONNECTED), 1800);
    return;
  }
  setTileOn(r, s->light != 1);  // optimistic; the next report confirms it
  lv_label_set_text(r.sub, tx(s->light != 1 ? L_ON : L_OFF));
  markPageStale(r.page);
}

// The printer's energy meter in kWh, NAN when it has none or no number.
float prnEnergyNow(const PrinterDef& d) {
  HaEntity e;
  // A cached value from before an HA outage is not a reading.
  if (!d.energy.length() || haLink() != HA_CONNECTED || !haGetEntity(d.energy, e) || !e.known) return NAN;
  char* end = nullptr;
  const float v = strtof(e.state.c_str(), &end);
  if (end == e.state.c_str() || *end || !isfinite(v)) return NAN;
  if (e.unit == "Wh") return v / 1000;
  if (e.unit == "MWh") return v * 1000;
  return v;
}

void prnEnergyLoad(PrnTrack& t) {
  Preferences p;
  if (!p.begin("prnkwh", false)) return;
  const String key = "e_" + t.id;
  if (p.getBytesLength(key.c_str()) == sizeof(PrnEnergy)) p.getBytes(key.c_str(), &t.energy, sizeof(PrnEnergy));
  p.end();
}

void prnEnergySave(const PrnTrack& t) {
  Preferences p;
  if (!p.begin("prnkwh", false)) return;
  p.putBytes(("e_" + t.id).c_str(), &t.energy, sizeof(PrnEnergy));
  p.end();
}

// The track for a printer id; a free one (id no longer configured) is taken over.
PrnTrack* prnTrackFor(const String& id) {
  for (PrnTrack& t : s_track)
    if (t.id == id) return &t;
  for (PrnTrack& t : s_track) {
    bool used = false;
    for (const PrinterDef& d : s_cfg.printers) used |= t.id.length() && d.id == t.id;
    if (used) continue;
    t = PrnTrack{};
    t.id = id;
    return &t;
  }
  return nullptr;
}

void prnWake() {
  presenceWake();
  if (nightScreenOff()) wakeDisplayFromTouch();  // a 0% night screen gets its short peek
}

void printerToast() {
  if (!s_prnToast.length() || frameActive()) return;
  deckToastShow(s_prnToast.c_str(), 8000);
  s_prnToast = "";
}

// An announced error is forgotten only once its source reports it gone, so a
// settings toggle, an unavailable entity or a code pushed off the kept list
// does not announce it again.
void prnPrune(PrnTrack& t, const PrinterState& s) {
  for (uint8_t i = 0; i < t.nAnnounced;) {
    const uint64_t key = t.announced[i];
    bool gone;
    if (key >> 63) gone = s.printErrorKnown && s.printError != (uint32_t)key;
    else {
      bool present = false;
      for (uint8_t j = 0; j < s.hmsCount && !present; j++) present = hmsKey(s.hms[j].attr, s.hms[j].code) == key;
      gone = s.hmsKnown && !present && s.hmsTotal <= s.hmsCount;
    }
    if (!gone) { i++; continue; }
    memmove(&t.announced[i], &t.announced[i + 1], (t.nAnnounced - i - 1) * sizeof(t.announced[0]));
    t.nAnnounced--;
  }
}

void prnAnnounce(PrnTrack& t, uint64_t key) {
  if (t.nAnnounced == PRN_ANNOUNCED) {
    memmove(&t.announced[0], &t.announced[1], (PRN_ANNOUNCED - 1) * sizeof(t.announced[0]));
    t.nAnnounced--;
  }
  t.announced[t.nAnnounced++] = key;
}

// The printer's page: its own pages ("printerPage") before pages shown with it, then
// one with its hero tile, then the most of its tiles. shown: only pages shown now.
const PageDef* prnPageDef(const String& id, bool shown) {
  const PageDef* best = nullptr;
  int top = -1;
  for (const PageDef& pd : s_cfg.pages) {
    const bool own = pd.printer == id;
    if (!own && (pd.when.kind != WHEN_PRINTER || (pd.when.printer != id && pd.when.printer != "*"))) continue;
    if (shown && pageIndexOf(pd.id) < 0) continue;
    int score = 0;
    bool hero = false;
    for (const TileDef& t : pd.tiles) {
      if (t.type != TILE_PRINTER || t.printer != id) continue;
      score++;
      hero |= t.show == PS_HERO;
    }
    if (!own && !score) continue;  // e.g. a fan page shown while printing
    if (hero) score += 1000;
    if (own) score += 100000;
    if (score > top) {
      top = score;
      best = &pd;
    }
  }
  return best;
}

// Its page shown now, else empty.
String prnPageId(const String& id) {
  const PageDef* pd = prnPageDef(id, true);
  return pd ? pd->id : String();
}

String s_followFrom;  // the page shown before the first followed print start
constexpr uint32_t FOLLOW_BACK_MS = 60000;
constexpr uint32_t FOLLOW_MAX_MS = 30 * 60000;  // back even if the bed never gets that cool
constexpr uint32_t FOLLOW_GO_MS = 30000;  // a page shown only while printing appears after the start
constexpr uint32_t FOLLOW_TOUCH_MS = 15000;  // a touch holds the page at least this long

bool prnHasPage(const String& id) { return prnPageDef(id, false) != nullptr; }

bool prnOnline(const String& id) {
  const PrinterState* s = printerFor(id);
  return s && s->link == PRN_ONLINE;
}

// printerFollowTick slides to the page once it is there.
void prnFollowStart(PrnTrack& t) {
  t.endMs = t.cooledMs = t.goMs = 0;
  if (!printerSettings.follow || !prnHasPage(t.id)) return;
  prnWake();
  bool held = t.follow;  // its last print is still shown: the way back stays
  for (const PrnTrack& o : s_track) held |= &o != &t && o.follow && (o.goMs || prnPageId(o.id).length());
  if (!held) s_followFrom = activePageId();  // also when already shown: a second printer's end comes back here
  t.follow = true;
  t.goMs = prnStamp();
}

// The followed print is over and its page was up long enough.
bool prnFollowOver(const PrnTrack& t, uint32_t now) {
  if (!t.endMs) return false;
  if (printerSettings.followBackMin) return now - t.endMs >= printerSettings.followBackMin * 60000UL;
  return (t.cooledMs && now - t.cooledMs >= FOLLOW_BACK_MS) || now - t.endMs >= FOLLOW_MAX_MS;
}

// whenSync: a followed print's page goes (its printer went offline): another printer
// still printing takes over, as a page turn would.
String printerFollowOther(const String& leaving) {
  if (!printerSettings.follow) return String();
  bool followed = false;
  for (const PrnTrack& t : s_track) followed |= t.follow && prnPageId(t.id) == leaving;
  if (!followed) return String();
  for (const PrnTrack& t : s_track) {
    if (!t.follow || t.endMs) continue;
    const PrinterState* s = printerFor(t.id);
    if (!prnPrinting(s) || s->link != PRN_ONLINE) continue;
    const PageDef* pd = prnPageDef(t.id, true);
    if (pd && pd->id != leaving && whenWanted(*pd)) return pd->id;  // not one going in the same pass
  }
  return String();
}

bool printerFollowHolds(const String& pageId) {
  for (const PrnTrack& t : s_track)
    if (t.follow && prnPageId(t.id) == pageId) return true;
  return false;
}

// A followed print goes back a minute after its bed cooled (30 min after the
// job at the latest), or to the home page followBackMin after the job, unless
// the user left the printer page; to a printer still printing first.
void printerFollowTick() {
  if (!printerSettings.follow) {
    for (PrnTrack& t : s_track) {
      t.follow = false;
      t.goMs = 0;
    }
    s_followFrom = "";
    return;
  }
  bool any = false;
  // Follow switched on, or the page made, with the print already running.
  for (PrnTrack& t : s_track)
    if (t.job && !t.follow && prnOnline(t.id)) prnFollowStart(t);
  const uint32_t now = millis();
  for (PrnTrack& t : s_track) {
    if (!t.follow) continue;
    const String pid = prnPageId(t.id);
    // Waits for its best page while that one is about to show (built late, or its condition just holds).
    const PageDef* want = prnPageDef(t.id, false);
    const bool ready = pid.length() && (!want || pid == want->id || !whenWanted(*want));
    if (t.goMs && (ready || now - t.goMs >= FOLLOW_GO_MS)) {
      t.goMs = 0;
      if (pid.length() && pid != activePageId()) autoNavTo(pid);
    }
    // The page goes while its printer is offline: the job is still followed when it returns.
    const bool page = pid.length() || (t.job && prnHasPage(t.id));
    if (page && !prnFollowOver(t, now)) {
      any = true;
      continue;
    }
    t.follow = false;
    t.goMs = 0;
    if (!pid.length() || activePageId() != pid) continue;
    String to = s_followFrom;
    if (printerSettings.followBackMin) {
      const int home = homePage();
      to = home < s_count && s_pages[home].def ? s_pages[home].def->id : String();
    }
    bool printing = false;
    for (const PrnTrack& o : s_track) {
      if (printing || !o.follow) continue;
      // Timed: one that finished too gets the rest of its time.
      if (o.endMs ? !printerSettings.followBackMin || prnFollowOver(o, now) : !prnOnline(o.id)) continue;
      const String op = prnPageId(o.id);
      if (!op.length()) continue;
      to = op;
      printing = !o.endMs;
    }
    if (to != pid && pageIndexOf(to) >= 0) autoNavTo(to);
  }
  if (!any) s_followFrom = "";
  // Several printers printing: their pages take turns (printerSettings.followTurnS) while
  // one of them is shown, holding a full turn (FOLLOW_TOUCH_MS at least) after a touch.
  static String s_turnPage;
  static uint32_t s_turnMs = 0;
  const String cur = activePageId();
  if (cur != s_turnPage) {
    s_turnPage = cur;
    s_turnMs = now;
  }
  const uint32_t turn = printerSettings.followTurnS * 1000UL;
  if (!turn || autoNavPending() ||
      now - s_turnMs < turn || now - touchLastActivity() < max(turn, FOLLOW_TOUCH_MS)) return;
  String pages[MAX_PRINTERS];
  int n = 0, at = -1;
  bool stuck = false;  // the shown page is a followed print that went offline
  for (const PrnTrack& t : s_track) {
    if (!t.follow || t.endMs) continue;
    const PrinterState* s = printerFor(t.id);
    if (prnPageId(t.id) == cur && (!s || s->link != PRN_ONLINE)) stuck = true;  // paused stays shown
    if (!prnPrinting(s) || s->link != PRN_ONLINE) continue;  // Skip offline printers during tile grace.
    const String pid = prnPageId(t.id);
    if (!pid.length() || pageIndexOf(pid) < 0) continue;
    if (pid == cur) at = n;
    pages[n++] = pid;
  }
  if (at >= 0 ? n < 2 : !(stuck && n)) return;
  s_turnMs = now;  // a slide that does not start is not retried every pass
  autoNavTo(pages[at >= 0 ? (at + 1) % n : 0], true);
}

// Job start / end edges (energy, bed cooled alert, follow) and new errors,
// tracked per printer id. The first state seen after boot only sets the baseline.
void printerEvents() {
  for (size_t i = 0; i < s_cfg.printers.size() && i < MAX_PRINTERS; i++) {
    const PrinterDef& def = s_cfg.printers[i];
    PrnTrack* tp = prnTrackFor(def.id);
    if (!tp) continue;
    PrnTrack& t = *tp;
    if (!t.loaded) {
      prnEnergyLoad(t);
      t.loaded = true;
    }
    const PrinterState* s = s_prnHave[i] ? s_prn[i] : nullptr;
    const bool shown = prnShown(s);
    // A printer gone past the grace (plug off) drops its bed alert: a cold bed at power-on is no news.
    if (!shown) t.cool = false;
    if (!shown || !s->gcodeState[0]) continue;
    const char* st = s->gcodeState;
    const bool job = !strcmp(st, "RUNNING") || !strcmp(st, "PREPARE") || !strcmp(st, "SLICING") || !strcmp(st, "PAUSE");
    const bool finished = !strcmp(st, "FINISH");
    const uint32_t hash = prnJobHash(*s, def.energy);
    if (job && !t.job) {
      // A job seen first after boot keeps its start only if it is the same job on the same meter.
      if (t.seen || t.energy.startHash != hash) {
        t.energy.start = t.seen ? prnEnergyNow(def) : NAN;
        t.energy.startHash = hash;
      }
      t.energy.last = NAN;
      t.energy.lastHash = 0;
      prnEnergySave(t);
      t.startLive = t.seen;
      t.cool = false;
      prnFollowStart(t);  // also a job found running after a restart
    } else if (job && t.startLive && t.energy.startHash != hash) {
      t.energy.startHash = hash;
      prnEnergySave(t);
    }
    if (t.seen && t.job && (finished || !strcmp(st, "FAILED"))) {
      t.cool = finished && printerSettings.coolAlert;
      if (finished) audioEvent(SND_FINISHED);
      const float to = prnEnergyNow(def);
      const bool ok = t.energy.startHash == hash && isfinite(t.energy.start) && isfinite(to) && to >= t.energy.start;
      t.energy.last = ok ? to - t.energy.start : NAN;
      t.energy.lastHash = ok ? hash : 0;
      t.energy.start = NAN;
      t.energy.startHash = 0;
      t.startLive = false;
      prnEnergySave(t);
      if (ok) Serial.printf("Printer %s: job used %.3f kWh\n", def.id.c_str(), t.energy.last);
    }
    t.seen = true;
    t.job = job;
    if (job) t.jobMs = prnStamp();
    if (t.follow && !job && !t.endMs) t.endMs = prnStamp();
    if (t.follow && !job && !t.cooledMs && !(isfinite(s->bed) && s->bed > printerSettings.coolTemp))
      t.cooledMs = prnStamp();
    if (t.cool && (!printerSettings.coolAlert || job)) t.cool = false;
    if (t.cool && isfinite(s->bed) && s->bed <= printerSettings.coolTemp) {
      t.cool = false;
      prnWake();
      char b[64];
      snprintf(b, sizeof(b), "%s: the bed has cooled to %.0f\xC2\xB0", def.name.c_str(), s->bed);
      s_prnToast = b;
      printerToast();
      audioEvent(SND_COOLED);
    }
    // A badge-worthy error that came after the baseline and was not announced yet.
    prnPrune(t, *s);
    PrinterAlert list[PRN_ALERT_MAX];
    const uint8_t n = printerAlerts(*s, list, PRN_ALERT_MAX);
    const PrinterAlert* fresh = nullptr;
    for (uint8_t k = 0; k < n; k++) {
      if (!list[k].fresh) continue;
      bool known = false;
      for (uint8_t j = 0; j < t.nAnnounced && !known; j++) known = t.announced[j] == list[k].key();
      if (known) continue;
      prnAnnounce(t, list[k].key());
      if (!fresh) fresh = &list[k];
    }
    if (!fresh) continue;
    Serial.printf("Printer %s: new error %08lX%08lX\n", def.id.c_str(), (unsigned long)fresh->attr, (unsigned long)fresh->code);
    audioEvent(SND_ERROR);
    if (!printerSettings.errorWake) continue;
    prnWake();
    const String pid = prnPageId(def.id);
    if (pid.length()) autoNavTo(pid);
  }
}

// The shown page's hero runs its nozzle along the fill's edge while
// printing; otherwise the nozzle is hidden. Fans turn on every refresh.
void heroTick() {
  if (!s_animFastDue) return;
  const uint32_t now = s_animMs;
  const bool lit = tilesShowing();
  const bool due = advSettings.charts60 || s_animDue;
  bool moved = prnFanTick(now, lit);
  for (TileRt& r : s_tiles) {
    if (r.def->type != TILE_PRINTER || r.def->show != PS_HERO || !r.detail) continue;
    const int h = lv_obj_get_height(r.obj);
    const bool run = lit && r.page == sh.active && !r.off && h > 3 * HERO_HEAD &&
                     !lv_obj_has_flag(r.icon, LV_OBJ_FLAG_HIDDEN) && prnPrinting(printerFor(*r.def));
    if (run == lv_obj_has_flag(r.detail, LV_OBJ_FLAG_HIDDEN)) showObj(r.detail, run);
    if (!run) continue;
    // Up and down, easing at both ends like a print head.
    const uint32_t ph = now % (2 * HERO_HEAD_MS);
    const float u = ph < HERO_HEAD_MS ? (float)ph / HERO_HEAD_MS : 2.0f - (float)ph / HERO_HEAD_MS;
    const float eased = u * u * (3 - 2 * u);
    if (prnDotMove(r, 8 + HERO_HEAD / 2.0f + eased * (h - 16 - HERO_HEAD), due)) moved = true;
  }
  if (due && prnFxTick(now, lit)) moved = true;
  if (!moved) return;
  s_sparkPaintMs = millis();  // like a chart glide: other pages snapshot rarely meanwhile
  s_animPainted = true;
}

}  // namespace deckui
