// "attention": the edge of a tile glows while its entity stays in a state too long.
#include "deck_ui_int.h"

#include <math.h>

#include <algorithm>

#include "display_ui.h"

namespace deckui {

constexpr uint32_t ATTN_PERIOD_MS = 4000, ATTN_GLOW_MS = 1800;
constexpr int ATTN_LINE = 2, ATTN_LINES = 3;  // px per line; each line inwards is fainter

static void invalidateEdge(lv_obj_t* o);

void attentionState(TileRt& r, const HaEntity& e) {
  const AttentionDef& a = r.def->attention;
  const bool lost = e.state == "unavailable" || e.state == "unknown";
  const bool held = a.state.length() && e.known && e.changedAt &&
                    (a.negate ? !lost && e.state != a.state : e.state == a.state);
  r.attnAt = held ? e.changedAt + a.minutes * 60 : 0;
  if (held || !r.attnOpa) return;
  r.attnOpa = 0;  // now: a page picture may be taken before the next tick
  invalidateEdge(r.obj);
  markPageStale(r.page);
}

// Amber, or red on a tile that is itself about that colour.
static uint32_t glowColor(const TileRt& r) {
  if (!lv_obj_has_state(r.obj, LV_STATE_CHECKED)) return C_WARN;
  const lv_color_hsv_t h = lv_color_to_hsv(lv_color_hex(tileOnFill(*r.def)));
  return h.s >= 30 && h.h >= 15 && h.h <= 65 ? C_CRIT : C_WARN;
}

void attentionDraw(lv_event_t* e) {
  lv_obj_t* o = lv_event_get_target_obj(e);
  const TileRt* r = tileOf(o);
  if (!r || !r->attnOpa) return;
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  const int radius = lv_obj_get_style_radius(o, LV_PART_MAIN);
  lv_draw_border_dsc_t d;
  lv_draw_border_dsc_init(&d);
  d.color = lv_color_hex(glowColor(*r));
  d.width = ATTN_LINE;
  for (int i = 0; i < ATTN_LINES; i++) {
    d.radius = LV_MAX(0, radius - i * ATTN_LINE);
    d.opa = r->attnOpa >> i;
    lv_draw_border(lv_event_get_layer(e), &d, &a);
    lv_area_increase(&a, -ATTN_LINE, -ATTN_LINE);
  }
}

// The edge only: the middle of the tile is not drawn again.
static void invalidateEdge(lv_obj_t* o) {
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  const int in = ATTN_LINE * ATTN_LINES, corner = LV_MAX(in, lv_obj_get_style_radius(o, LV_PART_MAIN));
  const lv_area_t parts[] = {{a.x1, a.y1, a.x2, a.y1 + corner - 1},
                             {a.x1, a.y2 - corner + 1, a.x2, a.y2},
                             {a.x1, a.y1 + corner, a.x1 + in - 1, a.y2 - corner},
                             {a.x2 - in + 1, a.y1 + corner, a.x2, a.y2 - corner}};
  for (const lv_area_t& p : parts)
    if (p.y2 >= p.y1) lv_obj_invalidate_area(o, &p);
}

void attentionTick() {
  if (!s_animDue) return;
  const time_t now = time(nullptr);
  const bool showing = tilesShowing() && backlightTimeValid();
  const uint32_t t = s_animMs % ATTN_PERIOD_MS;
  const float s = t < ATTN_GLOW_MS ? sinf((float)M_PI * t / ATTN_GLOW_MS) : 0;
  const lv_opa_t glow = (lv_opa_t)(255 * s * s);
  // An edge costs 7 ms to redraw on the 7B and 9 on the S3 (glass under it): with many
  // tiles glowing each takes a step in turn, at least every fourth frame.
  static size_t next = 0;
  const size_t n = s_tiles.size();
  const auto due = [now, showing](const TileRt& r) {
    return showing && r.page == sh.active && !r.off && r.attnAt && now >= r.attnAt;
  };
  int left = LV_MAX(2, (int)(std::count_if(s_tiles.begin(), s_tiles.end(), due) + 3) / 4);
  for (size_t k = 0, first = next; k < n && left; k++) {
    const size_t i = (first + k) % n;
    TileRt& r = s_tiles[i];
    if (!r.attnAt && !r.attnOpa) continue;
    lv_opa_t opa = due(r) ? glow : 0;
    if (!r.attnOpa && t > ATTN_GLOW_MS / 8) opa = 0;  // starts dark, not in the middle of a glow
    if (opa == r.attnOpa) continue;
    r.attnOpa = opa;
    if (r.page != sh.active) {
      markPageStale(r.page);  // its swipe image may hold the glow
      continue;
    }
    invalidateEdge(r.obj);
    next = i + 1;
    left--;
    s_sparkPaintMs = millis();
    s_animPainted = true;
  }
}

}  // namespace deckui
