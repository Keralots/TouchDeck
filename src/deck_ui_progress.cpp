// "progress": a ring round a tile's edge that shows how far a value is.
#include "deck_ui_int.h"
#include "deck_ui_ring.h"

namespace deckui {

// 0..1, negative without a value.
static float progressFrac(const ProgressDef& p, const String& id, bool own) {
  HaEntity e;
  if (!haGetEntity(id, e) || !e.known) return -1;
  const String d = entityDomain(id);
  float v;
  if (!haNumericState(e.state, v) || (!p.hasRange && (d == "number" || d == "input_number"))) {
    // Brightness, position, volume, a number's own range. A level just set from the
    // tile shows at once; another entity's only once HA reports it.
    const float f = own ? wishFrac(id, e) : sliderFrac(d, e);
    if (f < 0 || !p.hasRange) return f;
    v = f * 100;
  }
  return constrain((v - p.min) / (p.max - p.min), 0.0f, 1.0f);
}

void progressSet(TileRt& r, float frac, uint32_t rgb) {
  frac = frac > 0 ? frac : 0;
  if (frac == r.ringFrac && rgb == r.ringRgb) return;
  r.ringFrac = frac;
  r.ringRgb = rgb;
  lv_obj_invalidate(r.obj);
  markPageStale(r.page);
}

void progressState(TileRt& r) {
  const TileDef& d = *r.def;
  if (!d.progress.on) return;
  const bool own = !d.progress.entity.length();
  const uint32_t rgb = own && r.threshold ? sensorColour(r) : d.hasRingColor ? d.ringColor : tileAccent(d);
  progressSet(r, progressFrac(d.progress, own ? d.entity : d.progress.entity, own), rgb);
}

static bool ringOf(lv_obj_t* o, Ring& c) {
  const int bw = lv_obj_get_style_border_width(o, LV_PART_MAIN);
  c.w = (int16_t)(lv_obj_get_width(o) - 2 * bw);
  c.h = (int16_t)(lv_obj_get_height(o) - 2 * bw);
  ringBuild(c, lv_obj_get_style_radius(o, LV_PART_MAIN) - bw, LV_CLAMP(3, LV_MIN(c.w, c.h) / 40, 4));
  return c.len > 0;
}

// The Orbit clock's comet standing still at the value: the way there fades in from
// nothing at the top, a glowing head marks the end.
static void progressDraw(lv_event_t* e) {
  lv_obj_t* o = lv_event_get_target_obj(e);
  const TileRt* r = tileOf(o);
  Ring c = {};
  if (!r || r->ringFrac <= 0 || !ringOf(o, c)) return;
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  const int bw = lv_obj_get_style_border_width(o, LV_PART_MAIN), ox = a.x1 + bw, oy = a.y1 + bw;
  // On a lit tile the automatic colour is the fill's own.
  const bool lit = lv_obj_has_state(o, LV_STATE_CHECKED) && !r->def->hasRingColor && r->def->type != TILE_PRINTER;
  const lv_color_t col = lit ? lv_obj_get_style_text_color(o, LV_PART_MAIN) : lv_color_hex(r->ringRgb);
  lv_layer_t* L = lv_event_get_layer(e);
  if (r->ringFrac >= 1) {  // done: closed, no head
    ringStroke(L, c, ox, oy, 0, c.len, c.lw, col, LV_OPA_COVER);
    return;
  }
  const float head = c.len * r->ringFrac;
  ringTail(L, c, ox, oy, 0, head, col, 0, 255, false, 32);
  ringHead(L, c, ox, oy, head, col, lv_color_white());
}

// Room for the head's glow in the gap round the tile: lw 4 * RING_GLOW, less the band's middle.
static void progressExt(lv_event_t* e) { lv_event_set_ext_draw_size(e, 8); }

void progressMake(lv_obj_t* t) {
  lv_obj_add_flag(t, LV_OBJ_FLAG_OVERFLOW_VISIBLE);  // else LVGL cuts the glow at the tile's edge
  lv_obj_add_event_cb(t, progressDraw, LV_EVENT_DRAW_POST_END, nullptr);
  lv_obj_add_event_cb(t, progressExt, LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
  lv_obj_refresh_ext_draw_size(t);
}

}  // namespace deckui
