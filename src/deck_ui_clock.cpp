// Deck UI: clock tiles with a drawn style. One object over the whole tile draws
// the time; a frame invalidates only what moves in it. Roll and Orbit live here,
// the other styles are scenes (deck_ui_clock_*.cpp).
#include <math.h>
#include <string.h>
#include <sys/time.h>

#include <utility>

#include "board.h"
#include "deck_ui_clock.h"

namespace deckui {

constexpr uint32_t ROLL_MS = 620, ROLL_STAGGER_MS = 85, SLIDE_MS = 520, FLASH_MS = 650;
constexpr uint32_t AT_REST = 100000;  // el of a clock that is not changing
constexpr float TAIL_PART = 0.14f;  // comet tail, share of the ring

// Ring: Orbit, also the object's size.
struct ClockFx : Ring {
  lv_obj_t* obj;
  bool orbit;
  ClockScene* scene;  // the style when it is one
  bool sceneFits;     // else Roll
  bool tick;
  bool hasColor;
  uint32_t color, accent;
  char shown[6], from[6];  // "HH:MM", one-digit hours as " H"
  char ap[3];
  char date[20];
  bool anim;
  uint32_t t0, el;  // change start on the animation clock; ms into it as of the last tick
  bool colonLit;
  // Layout in object coordinates.
  const lv_font_t *f, *df, *uf;
  int16_t cell, colonW, tw, tx, ty;  // digit cell, colon cell, time width, time line box
  int16_t inkTop, inkH, colonDy, apX, apY;
  int16_t dateY, dateW;  // date line box top, -1 = no date; its width
  lv_area_t timeArea;
  // Orbit.
  float head;      // px along the ring as last drawn, < 0 = none yet
  int32_t minute;  // epoch minute last applied while shown
};

void clockFxFree(ClockFx* c) {
  if (!c) return;
  if (c->scene) {
    c->scene->~ClockScene();
    lv_free(c->scene);
  }
  lv_free(c);
}

// --- Shared by the styles ----------------------------------------------------------

const uint8_t CLOCK_DOTS[10][7] = {{14, 17, 17, 17, 17, 17, 14}, {4, 12, 4, 4, 4, 4, 14},  {14, 17, 1, 2, 4, 8, 31},
                                   {14, 17, 1, 6, 1, 17, 14},    {2, 6, 10, 18, 31, 2, 2}, {31, 16, 30, 1, 1, 17, 14},
                                   {6, 8, 16, 22, 17, 17, 14},   {31, 1, 2, 4, 8, 8, 8},   {14, 17, 17, 14, 17, 17, 14},
                                   {14, 17, 17, 15, 1, 2, 12}};

const lv_font_t* const CLOCK_FONT[CLOCK_FONTS] = {&deck_font_clock_72, &deck_font_clock_56, &lv_font_montserrat_40,
                                                  &deck_font_28, &deck_font_20, &deck_font_14};

int clockCellW(const lv_font_t* f) {
  int w = 0;
  for (char d = '0'; d <= '9'; d++) w = LV_MAX(w, (int)lv_font_get_glyph_width(f, d, 0));
  return w;
}

int clockColonDy(const lv_font_t* f) {
  lv_font_glyph_dsc_t d = {}, c = {};
  if (!lv_font_get_glyph_dsc(f, &d, '0', 0) || !lv_font_get_glyph_dsc(f, &c, ':', 0)) return 0;
  return (c.ofs_y * 2 + c.box_h - d.ofs_y * 2 - d.box_h) / 2;
}

bool Dirty::flush(lv_obj_t* o) const {
  lv_area_t c;
  lv_obj_get_coords(o, &c);
  for (int k = 0; k < n; k++) {
    lv_area_t r = a[k];
    lv_area_move(&r, c.x1, c.y1);
    lv_obj_invalidate_area(o, &r);
  }
  return n > 0;
}

void fillRect(lv_layer_t* L, const lv_area_t& a, lv_color_t col, int radius, lv_opa_t opa) {
  if (!areaHits(a, L->_clip_area)) return;
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.bg_color = col;
  d.bg_opa = opa;
  d.radius = radius;
  lv_draw_rect(L, &d, &a);
}

void drawGlyph(lv_layer_t* L, const lv_font_t* f, char ch, int x, int y, int w, lv_color_t col, lv_opa_t opa) {
  if (ch == ' ' || opa < 2) return;
  const lv_area_t a = {x, y, x + w - 1, y + lineH(f) - 1};
  if (!areaHits(a, L->_clip_area)) return;
  const char s[2] = {ch, 0};
  lv_draw_label_dsc_t d;
  lv_draw_label_dsc_init(&d);
  d.text = s;
  d.text_local = 1;
  d.font = f;
  d.color = col;
  d.opa = opa;
  d.align = LV_TEXT_ALIGN_CENTER;
  lv_draw_label(L, &d, &a);
}

// The largest font that leaves room for the motion around the time.
bool DigitRow::fit(int w, int h) {
  f = nullptr;
  for (const lv_font_t* k : CLOCK_FONT) {
    int t, ink;
    digitInk(k, t, ink);
    const int cw = clockCellW(k), colon = lv_font_get_glyph_width(k, ':', 0);
    if (ink > h * 30 / 100 || 4 * cw + colon > w * 86 / 100) continue;
    f = k;
    cell = (int16_t)cw;
    colonW = (int16_t)colon;
    inkTop = (int16_t)t;
    inkH = (int16_t)ink;
    colonDy = (int16_t)clockColonDy(k);
    return true;
  }
  return false;
}

void DigitRow::place(int w, int y) {
  top = (int16_t)y;
  int x = (w - 4 * cell - colonW) / 2;
  for (int i = 0; i < 5; i++) {
    xs[i] = (int16_t)x;
    x += i == 2 ? colonW : cell;
  }
}

void DigitRow::box(int i, float& x1, float& y1, float& x2, float& y2) const {
  x1 = xs[i] + cell * 0.08f;
  x2 = xs[i] + cell * 0.92f;
  y1 = top;
  y2 = top + inkH;
}

int DigitRow::points(int i, char v, float* px, float* py) const {
  if (v < '0' || v > '9') return 0;
  float x1, y1, x2, y2;
  box(i, x1, y1, x2, y2);
  const float gx = (x2 - x1) / 5, gy = (y2 - y1) / 7;
  int n = 0;
  for (int r = 0; r < 7; r++)
    for (int c = 0; c < 5; c++)
      if (clockDot(v, r, c)) px[n] = x1 + (c + 0.5f) * gx, py[n] = y1 + (r + 0.5f) * gy, n++;
  return n;
}

lv_area_t DigitRow::colonArea() const { return {xs[2], top - 4, xs[2] + colonW, top + inkH + 4}; }

void DigitRow::draw(lv_layer_t* L, int ox, int oy, int i, char ch, lv_color_t col) const {
  drawGlyph(L, f, ch, ox + xs[i] + (int)lroundf(offX[i]), oy + top - inkTop + (int)lroundf(offY[i]) + (i == 2 ? colonDy : 0),
            i == 2 ? colonW : cell, col);
}

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float easeOutBack(float t) {
  const float c = 1.5f, u = t - 1;
  return 1 + (c + 1) * u * u * u + c * u * u;
}
static float easeInOut(float t) { return t < 0.5f ? 2 * t * t : 1 - (2 - 2 * t) * (2 - 2 * t) / 2; }
static float easeOutCubic(float t) {
  const float u = 1 - t;
  return 1 - u * u * u;
}

static bool intersect(lv_area_t* out, const lv_area_t* a, const lv_area_t* b) {
  *out = {LV_MAX(a->x1, b->x1), LV_MAX(a->y1, b->y1), LV_MIN(a->x2, b->x2), LV_MIN(a->y2, b->y2)};
  return out->x1 <= out->x2 && out->y1 <= out->y2;
}

// --- Ring ----------------------------------------------------------------------

// The tile has an outline of its own (baked on Glass); a second line beside it looks doubled.
static bool outlined(const ClockFx& c) {
  const TileRt* r = tileOf(lv_obj_get_parent(c.obj));
  return r && !r->frameObj && (s_theme == THEME_DAYLIGHT || (s_theme == THEME_GLASS && wallBlur()));
}

static void drawRing(lv_layer_t* L, const ClockFx& c, int ox, int oy, lv_color_t text) {
  const lv_color_t acc = lv_color_hex(c.accent);
  if (!outlined(c)) ringStroke(L, c, ox, oy, 0, c.len, LV_MAX(1, c.lw / 2), text, LV_OPA_20);
  const float head = c.head < 0 ? 0 : c.head;
  const float tail = LV_MIN(head, c.len * TAIL_PART);
  ringStroke(L, c, ox, oy, 0, head - tail, c.lw, acc, LV_OPA_40);
  ringTail(L, c, ox, oy, head - tail, head, acc);
  if (c.el < FLASH_MS) {
    const float e = 1 - (float)c.el / FLASH_MS;
    ringStroke(L, c, ox, oy, 0, c.len, c.lw + (int)(c.lw * 1.4f * e), acc, (lv_opa_t)(230 * e));
  }
  ringHead(L, c, ox, oy, head, acc, lv_color_white());
}

// --- Time ----------------------------------------------------------------------

// One character in a cell, clipped to the cell's slot.
static void glyph(lv_layer_t* L, const lv_font_t* f, char ch, int x, int y, int w, const lv_area_t& slot,
                  lv_color_t col, lv_opa_t opa) {
  lv_area_t clip;
  if (!intersect(&clip, &slot, &L->_clip_area)) return;
  const lv_area_t keep = L->_clip_area;
  L->_clip_area = clip;
  drawGlyph(L, f, ch, x, y, w, col, opa);
  L->_clip_area = keep;
}

static lv_opa_t fade(float d, float span) { return (lv_opa_t)(255 * clampf(1 - fabsf(d) / span, 0, 1)); }

static void drawTime(lv_layer_t* L, const ClockFx& c, int ox, int oy, lv_color_t col) {
  // Changed digits roll in from the right one after another; Orbit slides them together.
  int rank[5] = {-1, -1, -1, -1, -1}, n = 0;
  const bool changing = c.el < AT_REST && c.from[0];
  for (int i = 4; i >= 0; i--)
    if (i != 2 && changing && c.shown[i] != c.from[i]) rank[i] = n++;
  const int m = c.inkH / 6 + 2;
  const int sy1 = oy + c.ty + c.inkTop - m, sy2 = oy + c.ty + c.inkTop + c.inkH + m;
  int x = ox + c.tx;
  const int y = oy + c.ty;
  for (int i = 0; i < 5; i++) {
    const int cw = i == 2 ? c.colonW : c.cell;
    const lv_area_t slot = {x, sy1, x + cw - 1, sy2};
    if (i == 2) {
      glyph(L, c.f, ':', x, y + c.colonDy, cw, slot, col, c.colonLit ? LV_OPA_COVER : LV_OPA_TRANSP);
    } else if (rank[i] < 0) {
      glyph(L, c.f, c.shown[i], x, y, cw, slot, col, LV_OPA_COVER);
    } else if (!c.orbit) {
      const float p = clampf(((float)c.el - rank[i] * (float)ROLL_STAGGER_MS) / ROLL_MS, 0, 1);
      const float travel = c.inkH * 1.25f, off = easeOutBack(p) * travel;
      glyph(L, c.f, c.from[i], x, y - (int)lroundf(off), cw, slot, col, fade(off, travel * 0.75f));
      glyph(L, c.f, c.shown[i], x, y + (int)lroundf(travel - off), cw, slot, col, fade(travel - off, travel * 0.75f));
    } else {
      const float e = easeInOut(clampf((float)c.el / SLIDE_MS, 0, 1)), travel = c.inkH * 0.5f;
      glyph(L, c.f, c.from[i], x, y - (int)lroundf(e * travel), cw, slot, col, (lv_opa_t)(255 * (1 - e)));
      glyph(L, c.f, c.shown[i], x, y + (int)lroundf((1 - e) * travel), cw, slot, col, (lv_opa_t)(255 * e));
    }
    x += cw;
  }
  if (c.ap[0]) {
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = c.ap;
    d.text_local = 1;
    d.font = c.uf;
    d.color = col;
    d.opa = LV_OPA_70;
    const lv_area_t a = {ox + c.apX, oy + c.apY, ox + c.apX + textW(c.ap, c.uf), oy + c.apY + lineH(c.uf) - 1};
    if (areaHits(a, L->_clip_area)) lv_draw_label(L, &d, &a);
  }
}

static void clockDraw(lv_event_t* e) {
  ClockFx* c = (ClockFx*)lv_event_get_user_data(e);
  if (!c || !c->f) return;
  lv_obj_t* o = lv_event_get_target_obj(e);
  lv_layer_t* L = lv_event_get_layer(e);
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  const lv_color_t text = lv_obj_get_style_text_color(o, LV_PART_MAIN);
  const lv_color_t ink = c->hasColor ? lv_color_hex(c->color) : text;
  if (c->sceneFits) {
    c->scene->draw(L, a.x1, a.y1, ink);
    return;
  }
  if (c->len > 0) drawRing(L, *c, a.x1, a.y1, text);
  drawTime(L, *c, a.x1, a.y1, ink);
  if (c->dateY >= 0) {
    const lv_area_t d = {a.x1, a.y1 + c->dateY, a.x1 + c->dateW - 1, a.y1 + c->dateY + lineH(c->df) - 1};
    if (!areaHits(d, L->_clip_area)) return;
    lv_draw_label_dsc_t ld;
    lv_draw_label_dsc_init(&ld);
    ld.text = c->date;
    ld.text_local = 1;
    ld.font = c->df;
    ld.color = text;
    ld.opa = LV_OPA_70;
    ld.align = LV_TEXT_ALIGN_CENTER;
    lv_draw_label(L, &ld, &d);
  }
}

// --- Tile ----------------------------------------------------------------------

static void orbitExt(lv_event_t* e) {
  lv_event_set_ext_draw_size(e, ((const ClockFx*)lv_event_get_user_data(e))->ext);
}

static ClockScene* sceneFor(int style) {
  switch (style) {
    case CLOCK_BLOCKS: return blocksScene();
    case CLOCK_BREAKOUT: return breakoutScene();
    case CLOCK_ROCKS: return rocksScene();
    default: return nullptr;
  }
}

static void sceneFree(ClockScene* s) {
  s->~ClockScene();
  lv_free(s);
}

void makeClockFx(TileRt& r, lv_obj_t* t) {
  ClockFx* c = (ClockFx*)lv_malloc_zeroed(sizeof(ClockFx));
  if (!c) return;
  r.cfx = c;
  c->obj = lv_obj_create(t);
  lv_obj_remove_style_all(c->obj);
  lv_obj_remove_flag(c->obj, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_remove_flag(t, LV_OBJ_FLAG_SCROLLABLE);
  c->orbit = r.def->clockStyle == CLOCK_ORBIT;
  c->scene = sceneFor(r.def->clockStyle);  // Roll when there is no memory for it
  c->tick = r.def->clockTick;
  c->hasColor = r.def->hasColor;
  c->color = r.def->color;
  c->accent = r.def->hasChartColor ? r.def->chartColor : C_OK;
  c->head = -1;
  c->el = AT_REST;
  c->colonLit = true;
  c->dateY = -1;
  lv_obj_add_event_cb(c->obj, clockDraw, LV_EVENT_DRAW_MAIN, c);
  if (!c->orbit) return;
  // The head's glow reaches into the gap round the tile.
  lv_obj_add_flag(t, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  for (lv_obj_t* o : {t, c->obj}) lv_obj_add_event_cb(o, orbitExt, LV_EVENT_REFR_EXT_DRAW_SIZE, c);
}

// The time ("color") over the date, centred (fitClock sizes them), or the drawn style.
void makeClockContent(TileRt& r, lv_obj_t* t) {
  if (r.def->clockStyle != CLOCK_CLASSIC) makeClockFx(r, t);
  if (r.cfx) return;
  lv_obj_set_flex_flow(t, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(t, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t* row = lv_obj_create(t);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(row, 4, 0);
  lv_obj_remove_flag(row, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  lv_obj_t* hm = lv_obj_create(row);
  lv_obj_remove_style_all(hm);
  lv_obj_set_size(hm, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(hm, LV_FLEX_FLOW_ROW);
  lv_obj_remove_flag(hm, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  if (r.def->hasColor) lv_obj_set_style_text_color(hm, lv_color_hex(r.def->color), 0);
  r.sub = lv_label_create(hm);
  r.colon = lv_label_create(hm);
  lv_label_set_text(r.colon, ":");
  r.colonLit = true;
  r.mins = lv_label_create(hm);
  r.unit = lv_label_create(row);
  lv_obj_set_style_text_opa(r.unit, LV_OPA_70, 0);
  r.name = lv_label_create(t);
  lv_obj_set_style_text_opa(r.name, LV_OPA_70, 0);
}

// The tile shows its def's new style; the rest of the page stays as it is.
void clockRestyle(TileRt& r) {
  lv_obj_t* t = r.obj;
  lv_obj_invalidate(t);
  if (r.cfx) {
    lv_obj_remove_event_cb_with_user_data(t, orbitExt, r.cfx);
    lv_obj_delete(r.cfx->obj);
    clockFxFree(r.cfx);
    r.cfx = nullptr;
    lv_obj_remove_flag(t, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_refresh_ext_draw_size(t);
  } else {
    lv_obj_delete(lv_obj_get_parent(lv_obj_get_parent(r.sub)));
    lv_obj_delete(r.name);
    r.sub = r.colon = r.mins = r.unit = r.name = nullptr;
    lv_obj_set_layout(t, LV_LAYOUT_NONE);
  }
  makeClockContent(r, t);
  if (r.pill) lv_obj_delete(r.pill);  // placed again for the new style
  r.pill = nullptr;
  r.pillW = 0;
  r.fitW = r.fitH = 0;
  applyClock(r);
  fitTile(r);
  markPageStale(r.page);
}

// Where the time and the date line are drawn, screen coordinates (an empty
// date area when there is none). False for the scenes: they move all over.
bool clockInk(const TileRt& r, lv_area_t& time, lv_area_t& date) {
  date = {0, 0, -1, -1};
  if (r.cfx) {
    const ClockFx& c = *r.cfx;
    if (c.sceneFits || !c.f) return false;
    lv_area_t o;
    lv_obj_get_coords(c.obj, &o);
    time = {o.x1 + c.tx, o.y1 + c.ty + c.inkTop, o.x1 + c.tx + c.tw, o.y1 + c.ty + c.inkTop + c.inkH};
    if (c.dateY >= 0) {
      const int w = textW(c.date, c.df), x = o.x1 + (c.dateW - w) / 2;
      date = {x, o.y1 + c.dateY, x + w, o.y1 + c.dateY + lineH(c.df)};
    }
    return true;
  }
  lv_obj_update_layout(r.obj);
  lv_area_t a;
  lv_obj_get_coords(lv_obj_get_parent(r.unit), &time);
  lv_obj_get_coords(r.sub, &a);
  int top, h;
  digitInk(lv_obj_get_style_text_font(r.sub, LV_PART_MAIN), top, h);
  time.y1 = a.y1 + top;
  time.y2 = time.y1 + h;
  if (!lv_obj_has_flag(r.name, LV_OBJ_FLAG_HIDDEN)) lv_obj_get_coords(r.name, &date);
  return true;
}

// "sun": sunrise and sunset in the bottom corners; "moon": the moon after the date.
// Only where they stay clear of the time and the date. Classic, Roll and Orbit;
// the scenes use the whole tile.
void clockSkyDraw(lv_event_t* e) {
  const size_t idx = (size_t)(uintptr_t)lv_event_get_user_data(e);
  if (idx >= s_tiles.size()) return;
  const TileRt& r = s_tiles[idx];
  const ClockFx* c = r.cfx;
  if (c && (c->sceneFits || !c->f)) return;
  if (!c && !r.unit) return;
  lv_obj_t* o = lv_event_get_target_obj(e);
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  int in = lv_obj_get_style_pad_left(o, LV_PART_MAIN);
  if (c && c->orbit) in = LV_MAX(in, c->lw * 4 + 5);  // clear of the ring, as the time is
  const int right = a.x2 - in - r.pillW;
  lv_area_t ink[2] = {{0, 0, -1, -1}, {0, 0, -1, -1}};  // time, date
  const lv_font_t* df;
  if (c) {
    ink[0] = c->timeArea;
    lv_area_move(&ink[0], a.x1, a.y1);
    df = c->df;
    if (c->dateY >= 0) {
      const int w = textW(c->date, df), x = a.x1 + (c->dateW - w) / 2;
      ink[1] = {x, a.y1 + c->dateY, x + w, a.y1 + c->dateY + lineH(df)};
    }
  } else {
    lv_obj_get_coords(lv_obj_get_parent(r.unit), &ink[0]);
    df = lv_obj_get_style_text_font(r.name, LV_PART_MAIN);
    if (!lv_obj_has_flag(r.name, LV_OBJ_FLAG_HIDDEN)) lv_obj_get_coords(r.name, &ink[1]);
  }
  auto clear = [&](const lv_area_t& m) {
    for (lv_area_t k : ink) {
      if (k.x2 < k.x1) continue;
      lv_area_increase(&k, 6, 2);
      if (areaHits(k, m)) return false;
    }
    return true;
  };
  lv_layer_t* layer = lv_event_get_layer(e);
  const lv_color_t text = lv_obj_get_style_text_color(o, LV_PART_MAIN);
  const lv_font_t* f = &deck_font_14;
  lv_area_t L = {0, 0, -1, -1}, R = L;
  char rise[8], set[8];
  bool sun = r.def->sun && sunToday(rise, set);
  if (sun) {
    const int y2 = a.y2 - in, y1 = y2 + 1 - lineH(f);
    L = {a.x1 + in, y1, a.x1 + in + sunMarkW(f, rise) - 1, y2};
    R = {right - sunMarkW(f, set) + 1, y1, right, y2};
    sun = R.x1 - L.x2 >= 8 && clear(L) && clear(R);
  }
  if (sun) {
    drawSunMark(layer, f, L.x1, L.y1, true, rise, text, LV_OPA_70);
    drawSunMark(layer, f, R.x1, R.y1, false, set, text, LV_OPA_70);
  }
  char pct[6];
  if (!r.def->moon || ink[1].x2 < ink[1].x1 || !moonToday(pct)) return;
  const int mx = ink[1].x2 + 3, s = moonMarkW(df, nullptr);
  const lv_area_t M = {mx, ink[1].y1, mx + s - 1, ink[1].y1 + s - 1};
  if (M.x2 > right || (sun && (areaHits(M, L) || areaHits(M, R)))) return;
  drawMoonMark(layer, df, mx, ink[1].y1, false, text, LV_OPA_70);
}

// Once a minute: new times or phase, or a new date that may move the marks.
void clockSkyTick(TileRt& r, const char* date) {
  if (!r.def->sun && !r.def->moon) return;
  uint32_t k = sunKey();
  for (const char* p = date; *p; p++) k = (k ^ (uint8_t)*p) * 16777619u;
  if (k == r.sunKey) return;
  r.sunKey = k;
  lv_obj_invalidate(r.obj);
  markPageStale(r.page);
}

// False when the tile is too small for the style and would show Roll.
bool clockStyleFits(const TileRt& r, int style) {
  ClockScene* s = sceneFor(style);
  if (!s) return style < CLOCK_BLOCKS;
  const bool ok = s->fit(lv_obj_get_width(r.obj), lv_obj_get_height(r.obj),
                         lv_obj_get_style_pad_left(r.obj, LV_PART_MAIN));
  sceneFree(s);
  return ok;
}


void fitClockFx(TileRt& r, int cw, int ch) {
  ClockFx* c = r.cfx;
  if (!c) return;
  const int pad = lv_obj_get_style_pad_left(r.obj, LV_PART_MAIN);
  c->w = (int16_t)(cw + 2 * pad);
  c->h = (int16_t)(ch + 2 * pad);
  lv_obj_set_pos(c->obj, -pad, -pad);
  lv_obj_set_size(c->obj, c->w, c->h);
  c->sceneFits = c->scene && c->scene->fit(c->w, c->h, pad);
  int aw = cw, ah = ch;
  c->len = 0;
  if (c->orbit) {
    ringBuild(*c, lv_obj_get_style_radius(r.obj, LV_PART_MAIN) - lv_obj_get_style_border_width(r.obj, LV_PART_MAIN));
    c->head = -1;
    lv_obj_refresh_ext_draw_size(r.obj);
    lv_obj_refresh_ext_draw_size(c->obj);
    const int keep = c->lw * 4 + 5;  // text stays clear of the ring and its head
    aw = LV_MIN(aw, c->w - 2 * keep);
    ah = LV_MIN(ah, c->h - 2 * keep);
  }
  aw -= r.pillW;
  const bool ampm = !netSettings.use24h;
  const lv_font_t* df = ch >= 120 ? &deck_font_20 : &deck_font_14;
  int dTop, dH;
  dateInk(df, dTop, dH);
  auto unitFont = [](const lv_font_t* f) { return lineH(f) >= 48 ? &deck_font_20 : &deck_font_14; };
  auto width = [&](const lv_font_t* f) {
    return 4 * clockCellW(f) + (int)lv_font_get_glyph_width(f, ':', 0) + (ampm ? 4 + textW("PM", unitFont(f)) : 0);
  };
  int best = -1, dated = -1;
  for (int i = 0; i < CLOCK_FONTS; i++) {
    int top, h;
    digitInk(CLOCK_FONT[i], top, h);
    if (width(CLOCK_FONT[i]) > aw || h > ah) continue;
    if (best < 0) best = i;
    if (h + LV_MAX(4, h / 5) + dH <= ah) {
      dated = i;
      break;
    }
  }
  if (best < 0) best = CLOCK_FONTS - 1;
  // Beside the timer pill the time stays large instead.
  const bool date = dated >= 0 && ((dated <= best + 1 && !r.pillW) || r.def->clockDate);
  const lv_font_t* f = CLOCK_FONT[date ? dated : best];
  c->f = f;
  c->df = df;
  c->uf = unitFont(f);
  c->cell = (int16_t)clockCellW(f);
  c->colonW = (int16_t)lv_font_get_glyph_width(f, ':', 0);
  c->tw = (int16_t)width(f);
  int top, h;
  digitInk(f, top, h);
  c->inkTop = (int16_t)top;
  c->inkH = (int16_t)h;
  const int gap = LV_MAX(4, h / 5);
  const int block = h + (date ? gap + dH : 0);
  const int bt = (c->h - block) / 2;
  c->ty = (int16_t)(bt - top);
  c->tx = (int16_t)((c->w - r.pillW - c->tw) / 2);
  c->dateW = (int16_t)(c->w - r.pillW);
  c->dateY = date ? (int16_t)(bt + h + gap - dTop) : -1;
  c->colonDy = (int16_t)clockColonDy(f);
  c->apX = (int16_t)(c->tx + 4 * c->cell + c->colonW + 4);
  c->apY = (int16_t)(c->ty + lineH(f) - lineH(c->uf) - (lineH(f) - lineH(c->uf)) / 5);
  const int m = h / 6 + 2;
  c->timeArea = {c->tx, c->ty + top - m, c->tx + c->tw, c->ty + top + h + m};
  lv_obj_invalidate(c->obj);
}

void applyClockFx(TileRt& r, const char* h, const char* m, const char* ap, const char* date) {
  ClockFx* c = r.cfx;
  char t[6];
  snprintf(t, sizeof(t), "%2s:%s", h, m);
  if (!strcmp(t, c->shown) && !strcmp(ap, c->ap) && !strcmp(date, c->date)) return;
  if (c->sceneFits) {  // runs on its own; kept for a fall back to Roll
    memcpy(c->shown, t, sizeof(c->shown));
    snprintf(c->ap, sizeof(c->ap), "%s", ap);
    snprintf(c->date, sizeof(c->date), "%s", date);
    return;
  }
  const bool live = c->shown[0] && strcmp(t, c->shown) && c->f && r.page == sh.active && tilesShowing();
  memcpy(c->from, c->shown, sizeof(c->from));
  memcpy(c->shown, t, sizeof(c->shown));
  snprintf(c->ap, sizeof(c->ap), "%s", ap);
  snprintf(c->date, sizeof(c->date), "%s", date);
  c->anim = live;
  c->t0 = s_animMs;
  c->el = live ? 0 : AT_REST;
  lv_obj_invalidate(c->obj);
  markPageStale(r.page);
}

// "HH:MM" at epoch t (12 h: " H:MM"), blank before the time is synced.
static void clockText(time_t t, char* out) {
  if (!t) {
    memcpy(out, "  :  ", 6);
    return;
  }
  struct tm lt;
  localtime_r(&t, &lt);
  const int h = netSettings.use24h ? lt.tm_hour : (lt.tm_hour + 11) % 12 + 1;
  snprintf(out, 6, netSettings.use24h ? "%02d:%02d" : "%2d:%02d", h, lt.tm_min);
}

// The texts once a second: the time zone rules are slow.
static const ClockNow& clockNow(const timeval& tv, bool synced) {
  static ClockNow n = {};
  static time_t at = -1;
  if (at != tv.tv_sec) {
    at = tv.tv_sec;
    clockText(synced ? at : 0, n.cur);
    clockText(synced ? at + 60 : 0, n.next);
    n.sec = synced ? (int)(at % 60) : 0;
    n.minute = (int32_t)(at / 60);
  }
  return n;
}

static uint32_t changeMs(const ClockFx& c) {
  return c.orbit ? LV_MAX(SLIDE_MS, FLASH_MS) : ROLL_MS + 3 * ROLL_STAGGER_MS;
}

void clockFxTick() {
  if (!(advSettings.clock60 ? s_animFastDue : s_animDue)) return;
  const uint32_t now = s_animMs;
  const bool showing = tilesShowing();
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  // The time on the glass: this frame shows at now, a refresh or two ahead of the loop.
  const int32_t lead = (int32_t)(now - millis());
  if (lead > -100 && lead < 200) {
    const int64_t us = (int64_t)tv.tv_usec + lead * 1000;
    tv.tv_sec += (time_t)(us >= 1000000 ? 1 : us < 0 ? -1 : 0);
    tv.tv_usec = (suseconds_t)(us >= 1000000 ? us - 1000000 : us < 0 ? us + 1000000 : us);
  }
  const bool synced = tv.tv_sec >= 1609459200;
  const bool lit = !synced || tv.tv_usec < 500000;
  bool painted = false;
  for (TileRt& r : s_tiles) {
    ClockFx* c = r.cfx;
    if (!c || r.off || !c->f) continue;
    const bool live = showing && r.page == sh.active;
    if (c->sceneFits) {
      ClockNow n = clockNow(tv, synced);
      n.ms = now;
      n.live = live;
      n.colon = lit || !live;
      if (c->scene->tick(c->obj, n)) {
        if (live) painted = true;
        else markPageStale(r.page);
      }
      continue;
    }
    lv_area_t o;
    lv_obj_get_coords(c->obj, &o);
    const bool on = lit || !live;
    if (on != c->colonLit) {
      c->colonLit = on;
      const int x = o.x1 + c->tx + 2 * c->cell;
      const lv_area_t a = {x, o.y1 + c->timeArea.y1, x + c->colonW - 1, o.y1 + c->timeArea.y2};
      lv_obj_invalidate_area(c->obj, &a);
      if (live) painted = true;
      else markPageStale(r.page);
    }
    if (!live) {
      if (c->anim) {
        c->anim = false;
        c->el = AT_REST;
        lv_obj_invalidate(c->obj);
        markPageStale(r.page);
      }
      continue;
    }
    // The header clock checks once a second: catch the minute on the frame it turns.
    if (synced && tv.tv_sec / 60 != c->minute) {
      c->minute = tv.tv_sec / 60;
      applyClock(r);
    }
    if (c->anim) {
      c->el = now - c->t0;
      if (c->el >= changeMs(*c)) {
        c->anim = false;
        c->el = AT_REST;
      }
      lv_area_t a = c->timeArea;
      lv_area_move(&a, o.x1, o.y1);
      lv_obj_invalidate_area(c->obj, &a);
      if (c->orbit) ringInvalidate(c->obj, *c, 0, c->len);
      painted = true;
    }
    if (synced && c->len > 0) {
      float sec = (float)(tv.tv_sec % 60) + tv.tv_usec / 1e6f;
      if (c->tick) sec = floorf(sec) + easeOutCubic(clampf((sec - floorf(sec)) / 0.3f, 0, 1));
      const float head = sec / 60 * c->len;
      if (c->head < 0 || fabsf(head - c->head) >= 1.0f / 8) {
        const float tail = c->len * TAIL_PART;
        if (c->head < 0 || head < c->head || head - c->head > c->len / 4)
          ringInvalidate(c->obj, *c, 0, c->len);
        else
          ringInvalidate(c->obj, *c, c->head - tail - 2, head + 1);
        c->head = head;
        painted = true;
        danim(DA_RING, (int32_t)(head * 100), (int32_t)now, lead, (int32_t)c->len);
      }
    }
  }
  if (!painted) return;
  s_sparkPaintMs = millis();  // like a gliding chart: other pages snapshot rarely meanwhile
  s_animPainted = true;
}

}  // namespace deckui
