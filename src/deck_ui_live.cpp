// Deck UI: moving details on a built-in Glass wallpaper. Water ripples under
// the moon or sun, stars twinkle, now and then a shooting star. Pixels change
// only between the tiles, in the shown page's baked background.
#include "deck_ui_int.h"
#include "deck_panel.h"
#include "src/core/lv_obj_draw_private.h"  // lv_obj_get_ext_draw_size: the cached value
#include <math.h>

namespace deckui {
namespace {

constexpr uint8_t FX_WATER = 1, FX_STARS = 2, FX_METEOR = 4;
constexpr int MAX_STARS = 40, SPARKLERS = 6, TWINKLES = 6;
// A redrawn area costs about as much as this many extra pixels (7B, measured).
constexpr int AREA_PX = 1300;

struct Star {
  int16_t x, y;
  uint8_t c[3], bg[3];  // the star and the sky around it
  uint16_t shown;
  float phase, rate;
  bool sparkler;
  uint32_t sparkAt;  // start of the next sparkle
  bool sparkDrawn;
};

struct Meteor {
  bool on = false;
  uint32_t start, dur;
  float sx, sy, dx, dy, len, tail;
  lv_area_t last;
  bool drawn = false;
};

struct Live {
  int page = -1;
  lv_draw_buf_t* glass = nullptr;
  uint32_t gen = 0;
  int scene = -1, w = 0, h = 0, keep = 256;
  ArtLive art = {};
  std::vector<uint32_t> key;
  std::vector<lv_area_t> rects;  // page-relative areas the wallpaper may not change
  lv_area_t head[3] = {};        // title, clock and WiFi as the mask has them
  uint8_t* mask = nullptr;       // one bit a pixel: covered
  int stride = 0;
  std::vector<Star> stars;
  Meteor met;
  uint32_t nextMeteor = 0, lastMs = 0, frame = 0;
  bool waterDrawn = false;
};
Live L;

uint8_t s_fx = FX_STARS | FX_METEOR;  // water off: about 5 ms a frame on the 7B
uint8_t s_bench = 0;  // 1: no pixel writes, 2: no redraw requests
uint16_t s_meteorMin = 7, s_meteorMax = 18, s_everyMs = 33;
// Bench counters for GET /api/deck/live, since the last read.
uint32_t s_liveFrames = 0, s_usSum = 0, s_usMax = 0, s_areasMax = 0, s_pxMax = 0;
uint32_t s_rnd = 0x9E3779B9;

uint32_t rnd() {
  s_rnd ^= s_rnd << 13;
  s_rnd ^= s_rnd >> 17;
  s_rnd ^= s_rnd << 5;
  return s_rnd;
}
float rndf() { return (rnd() >> 8) / 16777216.0f; }

inline void unpack(uint16_t q, int& r, int& g, int& b) {
  r = (q >> 8 & 0xF8) | q >> 13;
  g = (q >> 3 & 0xFC) | (q >> 9 & 0x03);
  b = (q << 3 & 0xF8) | (q >> 2 & 0x07);
}
inline uint16_t pack(int r, int g, int b) {
  r = r < 0 ? 0 : r > 255 ? 255 : r;
  g = g < 0 ? 0 : g > 255 ? 255 : g;
  b = b < 0 ? 0 : b > 255 ? 255 : b;
  return (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
}
inline bool covered(int x, int y) { return L.mask[y * L.stride + (x >> 3)] >> (x & 7) & 1; }
inline const uint16_t* sharpRow(int y) { return (const uint16_t*)(wallSharp()->data + (size_t)y * wallSharp()->header.stride); }
inline uint16_t* glassRow(int y) { return (uint16_t*)(L.glass->data + (size_t)y * L.glass->header.stride); }

bool clip(lv_area_t& a) {
  a.x1 = LV_MAX(a.x1, 0);
  a.y1 = LV_MAX(a.y1, 0);
  a.x2 = LV_MIN(a.x2, L.w - 1);
  a.y2 = LV_MIN(a.y2, L.h - 1);
  return a.x1 <= a.x2 && a.y1 <= a.y2;
}

void addRect(lv_obj_t* o, const lv_area_t& rc) {
  if (!o || lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  lv_area_move(&a, -rc.x1, -rc.y1);
  if (clip(a)) L.rects.push_back(a);
}

// The top bar's labels: the clock widens over a day and the WiFi mark follows it (#28).
void headAreas(Page& p, lv_area_t* out) {
  lv_obj_t* objs[3] = {p.title, p.clock, p.wifi};
  for (int i = 0; i < 3; i++) {
    out[i] = {};
    if (objs[i] && !lv_obj_has_flag(objs[i], LV_OBJ_FLAG_HIDDEN)) lv_obj_get_coords(objs[i], &out[i]);
  }
}

bool headMoved(Page& p) {
  lv_area_t now[3];
  headAreas(p, now);
  return memcmp(now, L.head, sizeof(now)) != 0;
}

// Tiles, frames and the top bar: everything drawn over the picture.
bool buildMask(Page& p) {
  L.rects.clear();
  headAreas(p, L.head);
  lv_area_t rc;
  lv_obj_get_coords(p.root, &rc);
  for (uint32_t i = 0; i < lv_obj_get_child_count(p.grid); i++) addRect(lv_obj_get_child(p.grid, i), rc);
  addRect(p.title, rc);
  addRect(p.clock, rc);
  addRect(p.wifi, rc);
  L.stride = (L.w + 7) / 8;
  heap_caps_free(L.mask);
  L.mask = (uint8_t*)heap_caps_calloc(L.stride, L.h, MALLOC_CAP_SPIRAM);
  if (!L.mask) return false;
  for (const lv_area_t& a : L.rects)
    for (int y = a.y1; y <= a.y2; y++)
      for (int x = a.x1; x <= a.x2; x++) L.mask[y * L.stride + (x >> 3)] |= 1 << (x & 7);
  return true;
}

// The parts of a that no tile covers, as few rects as the tile edges allow.
void gapRects(const lv_area_t& a, std::vector<lv_area_t>& out) {
  int ys[2 * 128 + 2], n = 0;
  ys[n++] = a.y1;
  ys[n++] = a.y2 + 1;
  for (const lv_area_t& r : L.rects) {
    if (n > 2 * 128) break;
    if (r.y1 > a.y1 && r.y1 <= a.y2) ys[n++] = r.y1;
    if (r.y2 + 1 > a.y1 && r.y2 + 1 <= a.y2) ys[n++] = r.y2 + 1;
  }
  std::sort(ys, ys + n);
  n = std::unique(ys, ys + n) - ys;
  const size_t before = out.size();
  for (int b = 0; b + 1 < n; b++) {
    const int y0 = ys[b], y1 = ys[b + 1] - 1;
    std::pair<int, int> cov[128];
    int c = 0;
    for (const lv_area_t& r : L.rects)
      if (c < 128 && r.y1 <= y0 && r.y2 >= y1 && r.x2 >= a.x1 && r.x1 <= a.x2) cov[c++] = {r.x1, r.x2};
    std::sort(cov, cov + c);
    int x = a.x1;
    const auto emit = [&](int x0, int x1) {
      // Same columns as a rect of the band above: grow it.
      for (size_t k = before; k < out.size(); k++)
        if (out[k].x1 == x0 && out[k].x2 == x1 && out[k].y2 == y0 - 1) {
          out[k].y2 = y1;
          return;
        }
      out.push_back({x0, y0, x1, y1});
    };
    for (int i = 0; i < c; i++) {
      if (cov[i].first > x) emit(x, cov[i].first - 1);
      x = LV_MAX(x, cov[i].second + 1);
    }
    if (x <= a.x2) emit(x, a.x2);
  }
}

uint32_t s_areas = 0, s_px = 0;
std::vector<lv_area_t> s_dirty;
void invalidate(lv_area_t a) {
  if (!clip(a) || (s_bench & 2)) return;
  gapRects(a, s_dirty);
}

bool overTile(const lv_area_t& a) {
  for (const lv_area_t& r : L.rects)
    if (r.x1 <= a.x2 && r.x2 >= a.x1 && r.y1 <= a.y2 && r.y2 >= a.y1) return true;
  return false;
}

bool overlaps(const lv_area_t& a, const lv_area_t& b);

// What LVGL draws over the page background outside the tile rects (background coords):
// other screen children, the top and system layers, extra page children, tile draw margins.
// Direct paint over them would cut them until their next redraw.
void foreignRects(Page& p, const lv_area_t& rc, std::vector<lv_area_t>& out) {
  const auto add = [&](lv_obj_t* o, bool always) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    const int32_t e = lv_obj_get_ext_draw_size(o);
    if (!always && e <= 0) return;
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    lv_area_increase(&a, LV_MAX(e, 0), LV_MAX(e, 0));
    lv_area_move(&a, -rc.x1, -rc.y1);
    if (clip(a)) out.push_back(a);
  };
  for (uint32_t i = 0; i < lv_obj_get_child_count(p.grid); i++) add(lv_obj_get_child(p.grid, i), false);
  for (uint32_t i = 0; i < lv_obj_get_child_count(p.root); i++) {
    lv_obj_t* o = lv_obj_get_child(p.root, i);
    add(o, o != p.grid && o != p.title && o != p.clock && o != p.wifi);
  }
  lv_obj_t* scr = lv_obj_get_screen(p.root);
  for (uint32_t i = 0; i < lv_obj_get_child_count(scr); i++)
    if (lv_obj_get_child(scr, i) != p.root) add(lv_obj_get_child(scr, i), true);
  for (lv_obj_t* layer : {lv_layer_top(), lv_layer_sys()})
    for (uint32_t i = 0; i < lv_obj_get_child_count(layer); i++) add(lv_obj_get_child(layer, i), true);
}

// The page root draws the background plainly: no fade, no transform, on the shown screen.
bool plainRoot(Page& p) {
  lv_obj_t* scr = lv_obj_get_screen(p.root);
  return scr == lv_screen_active() && lv_obj_get_style_opa(p.root, LV_PART_MAIN) == LV_OPA_COVER &&
         lv_obj_get_style_opa(scr, LV_PART_MAIN) == LV_OPA_COVER &&
         lv_obj_get_style_bg_image_opa(p.root, LV_PART_MAIN) == LV_OPA_COVER &&
         lv_obj_get_style_bg_image_recolor_opa(p.root, LV_PART_MAIN) == LV_OPA_TRANSP &&
         lv_obj_get_style_transform_scale_x(p.root, LV_PART_MAIN) == LV_SCALE_NONE &&
         lv_obj_get_style_transform_scale_y(p.root, LV_PART_MAIN) == LV_SCALE_NONE &&
         lv_obj_get_style_transform_rotation(p.root, LV_PART_MAIN) == 0 &&
         lv_obj_get_scroll_x(p.root) == 0 && lv_obj_get_scroll_y(p.root) == 0;
}

uint32_t s_directAreas = 0;  // bench: areas painted without LVGL, since the last read

// Joins areas while the joined one costs at most extraPx more pixels than both.
void joinAreas(std::vector<lv_area_t>& d, int extraPx) {
  for (bool joined = true; joined && d.size() > 1;) {
    joined = false;
    for (size_t i = 0; i < d.size() && !joined; i++)
      for (size_t j = i + 1; j < d.size(); j++) {
        const lv_area_t u = {LV_MIN(d[i].x1, d[j].x1), LV_MIN(d[i].y1, d[j].y1), LV_MAX(d[i].x2, d[j].x2),
                             LV_MAX(d[i].y2, d[j].y2)};
        if ((int)lv_area_get_size(&u) - (int)lv_area_get_size(&d[i]) - (int)lv_area_get_size(&d[j]) > extraPx ||
            overTile(u))
          continue;
        d[i] = u;
        d.erase(d.begin() + j);
        joined = true;
        break;
      }
  }
}

// Background only: copied straight into the framebuffers (an LVGL area costs ~230 us of
// overhead on the 7B); areas under anything else LVGL draws are invalidated.
void flushDirty() {
  std::vector<lv_area_t>& d = s_dirty;
  if (!d.empty() && L.page >= 0) {
    Page& p = s_pages[L.page];
    lv_area_t rc;
    lv_obj_get_coords(p.root, &rc);
    if (plainRoot(p) && lv_obj_get_style_bg_image_src(p.root, LV_PART_MAIN) == L.glass) {
      std::vector<lv_area_t> fr, direct;
      foreignRects(p, rc, fr);
      for (size_t i = 0; i < d.size();) {
        bool hit = false;
        for (const lv_area_t& f : fr) hit |= overlaps(d[i], f);
        if (hit) {
          i++;
          continue;
        }
        direct.push_back(d[i]);
        d.erase(d.begin() + i);
      }
      if (!direct.empty() && deckPaintDirect(L.glass, rc.x1, rc.y1, direct.data(), (int)direct.size())) {
        for (const lv_area_t& g : direct) s_px += lv_area_get_size(&g);
        s_directAreas += direct.size();
      } else {
        d.insert(d.end(), direct.begin(), direct.end());
      }
    }
    joinAreas(d, AREA_PX);
    for (lv_area_t g : d) {
      s_px += lv_area_get_size(&g);
      lv_area_move(&g, rc.x1, rc.y1);
      lv_obj_invalidate_area(p.root, &g);
      s_areas++;
    }
  }
  d.clear();
}

void restoreArea(lv_area_t a) {
  if (!clip(a)) return;
  for (int y = a.y1; y <= a.y2; y++) {
    const uint16_t* s = sharpRow(y);
    uint16_t* d = glassRow(y);
    for (int x = a.x1; x <= a.x2; x++)
      if (!covered(x, y)) d[x] = s[x];
  }
}

// ---- water ----

int16_t s_win[257];  // raised cosine 0..256, so the ripple fades out at the sides

int halfAt(int y) {
  const float m = std::min(L.w, L.h), t = (float)(y - L.art.horizon) / L.h;
  return (int)((.03f + .20f * t) * 2.0f * m);
}

// One frame of the water: every row of the glitter paths shifted sideways,
// read from the unmoved picture. amp 0 puts the picture back.
void drawWater(uint32_t ms, float amp) {
  if (s_bench & 1) return;
  const float T = ms / 1000.0f, m = std::min(L.w, L.h);
  const int hor = L.art.horizon;
  for (int b = 0; b < L.art.bodies; b++) {
    const int bx = (int)L.art.body[b].x;
    if (L.art.body[b].path < .05f) continue;
    for (int y = hor + 1; y < L.h; y++) {
      const float t = (float)(y - hor) / L.h, q = 11 * logf(1 + t * 14);
      const float fade = std::min(1.0f, (y - hor) / 6.0f);
      const float off = amp * fade * (.35f + 9 * t) * m / 600 *
                        (.62f * sinf(q * 1.9f - T * 1.6f) + .38f * sinf(q * 3.3f + T * 1.05f + 1.3f));
      const int half = halfAt(y), x0 = std::max(0, bx - half), x1 = std::min(L.w - 1, bx + half);
      const int offQ = (int)lrintf(off * 16);  // 1/16 px
      const uint32_t step = (256u << 16) / (half + 1);
      const uint16_t* s = sharpRow(y);
      uint16_t* d = glassRow(y);
      const uint8_t* mrow = L.mask + y * L.stride;
      for (int x = x0; x <= x1; x++) {
        if (mrow[x >> 3] >> (x & 7) & 1) continue;
        const int wv = s_win[((uint32_t)std::abs(x - bx) * step) >> 16];
        const int sx = x * 16 + ((offQ * wv) >> 8);
        int i = sx >> 4;
        const int f = sx & 15;
        if (i < 0) i = 0;
        if (i >= L.w - 1) i = L.w - 2;
        if (!f) {
          d[x] = s[i];
          continue;
        }
        // Red and blue in one word, green in another: no carry between them.
        const uint32_t a = s[i], c = s[i + 1];
        d[x] = (uint16_t)(((((a & 0xF81F) * (16 - f) + (c & 0xF81F) * f) >> 4) & 0xF81F) |
                          ((((a & 0x07E0) * (16 - f) + (c & 0x07E0) * f) >> 4) & 0x07E0));
      }
    }
  }
}

void invalidateWater() {
  const int hor = L.art.horizon;
  for (int b = 0; b < L.art.bodies; b++) {
    if (L.art.body[b].path < .05f) continue;
    const int bx = (int)L.art.body[b].x;
    for (int y0 = hor + 1; y0 < L.h; y0 += 32) {
      const int y1 = std::min(L.h - 1, y0 + 31), half = halfAt(y1);
      invalidate({bx - half, y0, bx + half, y1});
    }
  }
}

// ---- stars ----

int luma(int r, int g, int b) { return (r * 77 + g * 150 + b * 29) >> 8; }

void findStars() {
  L.stars.clear();
  if (L.art.night < .2f) return;
  struct Cand { int16_t x, y; int16_t d; };
  std::vector<Cand> cands;
  int end = L.art.skyEnd;
  if (L.art.horizon > 0) end = std::min(end, L.art.horizon - 2);
  for (int y = 3; y < end - 2; y++) {
    const uint16_t *s0 = sharpRow(y - 2), *s1 = sharpRow(y - 1), *s = sharpRow(y), *s3 = sharpRow(y + 1), *s4 = sharpRow(y + 2);
    for (int x = 3; x < L.w - 3; x++) {
      if (covered(x, y)) continue;
      int r, g, b;
      unpack(s[x], r, g, b);
      const int c = luma(r, g, b);
      int n1 = 0, ring = 0;
      for (uint16_t q : {s[x - 1], s[x + 1], s1[x], s3[x]}) {
        unpack(q, r, g, b);
        n1 = std::max(n1, luma(r, g, b));
      }
      if (c < n1 + 6) continue;
      for (uint16_t q : {s[x - 2], s[x + 2], s0[x], s4[x]}) {
        unpack(q, r, g, b);
        ring += luma(r, g, b);
      }
      const int d = c - ring / 4;
      if (d >= 14) cands.push_back({(int16_t)x, (int16_t)y, (int16_t)d});
    }
  }
  std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d > b.d; });
  const uint32_t now = millis();
  for (const Cand& k : cands) {
    if ((int)L.stars.size() >= MAX_STARS) break;
    Star st = {};
    st.x = k.x;
    st.y = k.y;
    int r, g, b;
    unpack(sharpRow(k.y)[k.x], r, g, b);
    st.c[0] = r, st.c[1] = g, st.c[2] = b;
    int br = 0, bg = 0, bb = 0;
    for (uint16_t q : {sharpRow(k.y)[k.x - 2], sharpRow(k.y)[k.x + 2], sharpRow(k.y - 2)[k.x], sharpRow(k.y + 2)[k.x]}) {
      unpack(q, r, g, b);
      br += r, bg += g, bb += b;
    }
    st.bg[0] = br / 4, st.bg[1] = bg / 4, st.bg[2] = bb / 4;
    st.shown = sharpRow(k.y)[k.x];
    st.phase = rndf() * 6.283f;
    st.rate = 1.6f + rndf() * 2.8f;
    st.sparkler = (int)L.stars.size() < SPARKLERS;
    st.sparkAt = now + 1500 + rnd() % 9000;
    L.stars.push_back(st);
  }
}

int armLen() { return std::max(2, (int)lrintf(std::min(L.w, L.h) / 600.0f * 4)); }

// Every redrawn area has a cost of its own: sparkles each call, the plain
// twinkle round robin, a few stars a call.
size_t s_starAt = 0;
void drawStars(uint32_t ms) {
  const float T = ms / 1000.0f, night = L.art.night;
  const int arm = armLen();
  const size_t n = L.stars.size();
  int budget = TWINKLES;
  for (size_t k = 0; k < n + SPARKLERS; k++) {
    // First the sparklers, then the round robin from where it stopped.
    const size_t idx = k < SPARKLERS ? k : (s_starAt + k - SPARKLERS) % n;
    if (idx >= n) continue;
    Star& st = L.stars[idx];
    if (k >= SPARKLERS && (st.sparkler || budget <= 0)) {
      if (budget <= 0) {
        s_starAt = idx;
        break;
      }
      continue;
    }
    float f = 1 + .6f * night * sinf(st.phase + T * st.rate);
    float spark = 0;
    if (st.sparkler) {
      const int32_t into = (int32_t)(ms - st.sparkAt);
      if (into >= 0 && into < 900) {
        const float p = into / 900.0f, e = sinf((float)M_PI * p);
        spark = e * e * night;
      } else if (into >= 900) {
        st.sparkAt = ms + 4000 + rnd() % 8000;
      }
    }
    f += 1.4f * spark;
    const uint16_t q = pack(st.bg[0] + (int)((st.c[0] - st.bg[0]) * f), st.bg[1] + (int)((st.c[1] - st.bg[1]) * f),
                            st.bg[2] + (int)((st.c[2] - st.bg[2]) * f));
    if (spark > .01f || st.sparkDrawn) {
      // The cross of a sparkle, then the plain star once it is over.
      const lv_area_t box = {st.x - arm, st.y - arm, st.x + arm, st.y + arm};
      lv_area_t c = box;
      if (!clip(c)) continue;
      restoreArea(c);
      if (spark > .01f) {
        const int lit = L.keep * 235 >> 8;
        for (int d = 1; d <= arm; d++) {
          const float k = spark * .85f * powf(1 - (float)d / (arm + 1), 1.5f);
          const int pts[4][2] = {{st.x - d, st.y}, {st.x + d, st.y}, {st.x, st.y - d}, {st.x, st.y + d}};
          for (const auto& pt : pts) {
            if (pt[0] < 0 || pt[1] < 0 || pt[0] >= L.w || pt[1] >= L.h || covered(pt[0], pt[1])) continue;
            uint16_t& px = glassRow(pt[1])[pt[0]];
            int r, g, b;
            unpack(px, r, g, b);
            px = pack(r + (int)((lit - r) * k), g + (int)((lit - g) * k), b + (int)(((L.keep * 250 >> 8) - b) * k));
          }
        }
      }
      glassRow(st.y)[st.x] = q;
      st.shown = q;
      st.sparkDrawn = spark > .01f;
      invalidate(c);
      continue;
    }
    if (k < SPARKLERS || q == st.shown) continue;
    glassRow(st.y)[st.x] = q;
    st.shown = q;
    invalidate({st.x, st.y, st.x, st.y});
    budget--;
  }
}

void restoreStars() {
  const int arm = armLen();
  for (Star& st : L.stars) {
    restoreArea({st.x - arm, st.y - arm, st.x + arm, st.y + arm});
    st.shown = sharpRow(st.y)[st.x];
    st.sparkDrawn = false;
  }
}

// ---- shooting star ----

void startMeteor(uint32_t ms) {
  Meteor& mt = L.met;
  const float m = std::min(L.w, L.h);
  int end = L.art.skyEnd;
  if (L.art.horizon > 0) end = std::min(end, L.art.horizon);
  mt.sx = L.w * (.12f + .76f * rndf());
  mt.sy = HEADER_H + (end - HEADER_H) * (.05f + .35f * rndf());
  const float ang = (18 + 17 * rndf()) * (float)M_PI / 180, dir = mt.sx < L.w / 2 ? 1 : -1;
  mt.dx = cosf(ang) * dir;
  mt.dy = sinf(ang);
  mt.len = m * (.35f + .2f * rndf());
  mt.tail = m * (.10f + .06f * rndf());
  mt.start = ms;
  mt.dur = 650 + rnd() % 450;
  mt.on = true;
  mt.drawn = false;
}

void drawMeteor(uint32_t ms) {
  Meteor& mt = L.met;
  const float p = (float)(ms - mt.start) / mt.dur;
  if (mt.drawn) restoreArea(mt.last);
  lv_area_t dirty = mt.last;
  const bool had = mt.drawn;
  mt.drawn = false;
  if (p >= 1) {
    mt.on = false;
    if (had) invalidate(dirty);
    return;
  }
  const float env = std::min(1.0f, p / .12f) * (1 - std::max(0.0f, (p - .7f) / .3f));
  const float hx = mt.sx + mt.dx * mt.len * p, hy = mt.sy + mt.dy * mt.len * p;
  const float tl = std::min(mt.tail, mt.len * p + 1);
  const float tx = hx - mt.dx * tl, ty = hy - mt.dy * tl;
  lv_area_t box = {(int32_t)floorf(std::min(hx, tx)) - 3, (int32_t)floorf(std::min(hy, ty)) - 3,
                   (int32_t)ceilf(std::max(hx, tx)) + 3, (int32_t)ceilf(std::max(hy, ty)) + 3};
  if (!clip(box)) {
    if (had) invalidate(dirty);
    return;
  }
  const int cr = L.keep * 215 >> 8, cg = L.keep * 230 >> 8, cb = L.keep * 255 >> 8;
  for (int y = box.y1; y <= box.y2; y++) {
    uint16_t* d = glassRow(y);
    for (int x = box.x1; x <= box.x2; x++) {
      if (covered(x, y)) continue;
      const float vx = x + .5f - tx, vy = y + .5f - ty;
      const float u = (vx * mt.dx + vy * mt.dy) / tl, perp = fabsf(vx * mt.dy - vy * mt.dx);
      float k = 0;
      if (u >= 0 && u <= 1) k = u * u * std::max(0.0f, 1 - perp / 1.3f);
      const float hdx = x + .5f - hx, hdy = y + .5f - hy;
      k = std::max(k, std::max(0.0f, 1 - sqrtf(hdx * hdx + hdy * hdy) / 2.4f));
      k = std::min(1.0f, k * env);
      if (k < .02f) continue;
      int r, g, b;
      unpack(d[x], r, g, b);
      d[x] = wallDither565(r + (int)((cr - r) * k), g + (int)((cg - g) * k), b + (int)((cb - b) * k), x, y);
    }
  }
  mt.last = box;
  mt.drawn = true;
  if (had) {
    dirty.x1 = LV_MIN(dirty.x1, box.x1);
    dirty.y1 = LV_MIN(dirty.y1, box.y1);
    dirty.x2 = LV_MAX(dirty.x2, box.x2);
    dirty.y2 = LV_MAX(dirty.y2, box.y2);
  } else {
    dirty = box;
  }
  invalidate(dirty);
}

// ---- photo effects: moving light on an own picture ----

constexpr int SCENE_PHOTO = 1000;
constexpr uint8_t PFX_GLOW = 1, PFX_SPARKS = 2, PFX_EMBERS = 4, PFX_SMOKE = 8, PFX_GLITCH = 16;
constexpr int MAX_GLOWS = 4, MAX_SPARKS = 28, MAX_EMBERS = 30, PUFFS = 4, SLICES = 5;
constexpr int MAX_SLICES = SLICES * WALL_FX_PCT_MAX / 100;
enum { FX_GLOW, FX_SPARKS, FX_EMBERS, FX_SMOKE, FX_GLITCH };  // index into WallFx arrays

// Weight maps (0..255 over the box) are made once, so a frame only scales them.
// under: picture + smoke per box pixel as 0x00RRGGBB (UNDER_SKIP: covered or off screen, UNDER_LIT: smoke on it),
// so the pulse redraws every frame as under + add[map]; span: first and last nonzero map column per row.
struct Glow {
  float x, y, r;
  int p;
  bool dirty;
  lv_area_t box;
  std::vector<uint8_t> map;
  std::vector<uint32_t> under;
  std::vector<int16_t> span;
  uint16_t add[3][256];
};
constexpr uint32_t UNDER_SKIP = 0x80000000u, UNDER_LIT = 0x40000000u;
struct Mote { float x, y, vx, vy, life, max, size, phase; lv_area_t last; bool drawn; };
struct Puff { float x, y, r, vx, phase; int a; uint32_t at; lv_area_t box; std::vector<uint8_t> map; };
struct Photo {
  uint16_t* base = nullptr;  // picture + glow + smoke; sparks, embers and the glitch restore from it
  std::vector<Glow> glows;
  std::vector<Mote> sparks, embers;
  Puff puffs[PUFFS];
  lv_area_t slices[MAX_SLICES];
  std::vector<lv_area_t> jobs;  // slow-layer rows still to compose, see runCompose
  std::vector<lv_area_t> shown;  // areas of those jobs, copied to the glass once all are composed
  int nSlices = 0, puffTurn = 0;
  uint32_t glitchAt = 0, glitchEnd = 0, lastMs = 0;
  uint8_t fx = 0;
  WallFx cfg;
  int col[WALL_FX_COLORS][3];
  float amt[WALL_FX_N], spd[WALL_FX_N];  // cfg in 1.0 = 100 %
  uint32_t gen = 0;  // base and maps belong to this picture and size
  int w = 0, h = 0;
};
Photo PH;

inline uint16_t* baseRow(int y) { return PH.base + (size_t)y * L.w; }
inline int clamp255(int v) { return v > 255 ? 255 : v; }

void restoreFromBase(lv_area_t a) {
  if (!clip(a)) return;
  const size_t from = s_dirty.size();
  gapRects(a, s_dirty);
  for (size_t k = from; k < s_dirty.size(); k++) {
    const lv_area_t& g = s_dirty[k];
    for (int y = g.y1; y <= g.y2; y++) memcpy(glassRow(y) + g.x1, baseRow(y) + g.x1, (g.x2 - g.x1 + 1) * 2);
  }
}

bool overlaps(const lv_area_t& a, const lv_area_t& b) {
  return a.x1 <= b.x2 && a.x2 >= b.x1 && a.y1 <= b.y2 && a.y2 >= b.y1;
}

// The slow layer for area a: picture plus every glow and smoke puff on it, into base.
void composeBase(lv_area_t a) {
  if (!clip(a)) return;
  Glow* gl[MAX_GLOWS];
  const Puff* pf[PUFFS];
  int ng = 0, np = 0;
  for (Glow& g : PH.glows)
    if ((PH.fx & PFX_GLOW) && overlaps(g.box, a)) gl[ng++] = &g;
  for (const Puff& p : PH.puffs)
    if ((PH.fx & PFX_SMOKE) && p.r > 0 && overlaps(p.box, a)) pf[np++] = &p;
  const int keep = L.keep;
  for (int y = a.y1; y <= a.y2; y++) {
    const uint16_t* s = sharpRow(y);
    uint16_t* b = baseRow(y);
    const uint8_t* mrow = L.mask + y * L.stride;
    const uint8_t* grow[MAX_GLOWS];
    uint32_t* urow[MAX_GLOWS];
    const uint8_t* prow[PUFFS];
    for (int i = 0; i < ng; i++) {
      const bool in = y >= gl[i]->box.y1 && y <= gl[i]->box.y2;
      const size_t off = (size_t)(y - gl[i]->box.y1) * (gl[i]->box.x2 - gl[i]->box.x1 + 1);
      grow[i] = in ? gl[i]->map.data() + off : nullptr;
      urow[i] = in ? gl[i]->under.data() + off : nullptr;
    }
    for (int i = 0; i < np; i++)
      prow[i] = y >= pf[i]->box.y1 && y <= pf[i]->box.y2
                    ? pf[i]->map.data() + (size_t)(y - pf[i]->box.y1) * (pf[i]->box.x2 - pf[i]->box.x1 + 1)
                    : nullptr;
    for (int x = a.x1; x <= a.x2; x++) {
      // Covered pixels are never shown; base keeps the plain picture there.
      if (mrow[x >> 3] >> (x & 7) & 1) {
        b[x] = s[x];
        continue;
      }
      int sr = 0, sg = 0, sb = 0;
      for (int i = 0; i < np; i++) {
        if (!prow[i] || x < pf[i]->box.x1 || x > pf[i]->box.x2) continue;
        const int w = prow[i][x - pf[i]->box.x1] * pf[i]->a;
        const int* c = PH.col[FX_SMOKE];
        sr += c[0] * w, sg += c[1] * w, sb += c[2] * w;
      }
      int r, g, bl;
      unpack(s[x], r, g, bl);
      bool lit = sr | sg | sb;
      if (lit) {
        // w is 255 x 255 at most: >> 16 brings the colour back to 0..255, keep scales it for the dimming.
        r = clamp255(r + ((sr >> 16) * keep >> 8));
        g = clamp255(g + ((sg >> 16) * keep >> 8));
        bl = clamp255(bl + ((sb >> 16) * keep >> 8));
      }
      // Same sum as glowDraw, so a glow redraw continues this pixel exactly.
      int ar = 0, ag = 0, ab = 0;
      for (int i = 0; i < ng; i++) {
        Glow& gw = *gl[i];
        if (!grow[i] || x < gw.box.x1 || x > gw.box.x2) continue;
        urow[i][x - gw.box.x1] = (uint32_t)(r << 16 | g << 8 | bl) | (lit ? UNDER_LIT : 0);
        gw.dirty = true;
        const uint8_t m = grow[i][x - gw.box.x1];
        ar += gw.add[0][m], ag += gw.add[1][m], ab += gw.add[2][m];
      }
      if (ar | ag | ab) {
        r = clamp255(r + ar), g = clamp255(g + ag), bl = clamp255(bl + ab);
        lit = true;
      }
      b[x] = lit ? wallDither565(r, g, bl, x, y) : s[x];
    }
  }
}

// Slow-layer work waits here and runs in row bands within a time budget per frame, so a big
// glow or smoke puff never makes one frame miss the panel; the glass gets it all in one frame.
constexpr int COMPOSE_ROWS = 16;
constexpr uint32_t COMPOSE_BUDGET_US = 2000;

void queueCompose(lv_area_t a) {
  if (!clip(a)) return;
  PH.jobs.push_back(a);
  PH.shown.push_back(a);
}

void clearCompose() {
  PH.jobs.clear();
  PH.shown.clear();
}

void runCompose(uint32_t budgetUs) {
  const uint32_t t0 = micros();
  while (!PH.jobs.empty()) {
    lv_area_t& a = PH.jobs.front();
    const int32_t y2 = LV_MIN(a.y2, a.y1 + COMPOSE_ROWS - 1);
    composeBase({a.x1, a.y1, a.x2, y2});
    a.y1 = y2 + 1;
    if (a.y1 > a.y2) PH.jobs.erase(PH.jobs.begin());
    if (micros() - t0 >= budgetUs) break;
  }
  if (PH.jobs.empty()) {
    for (const lv_area_t& a : PH.shown) restoreFromBase(a);
    PH.shown.clear();
  }
}

uint32_t s_glowUsSum = 0, s_glowUsMax = 0, s_glowFrames = 0, s_glowPxMax = 0;  // bench, since the last read

// under from the plain picture with this page's skip marks; the queued puffs bring the smoke back in.
void glowUnder(Glow& g) {
  const int n = g.box.x2 - g.box.x1 + 1;
  for (int j = 0; j < n; j++) {
    const int y = g.box.y1 + j;
    uint32_t* u = g.under.data() + (size_t)j * n;
    for (int i = 0; i < n; i++) {
      const int x = g.box.x1 + i;
      if (x < 0 || y < 0 || x >= L.w || y >= L.h || covered(x, y)) {
        u[i] = UNDER_SKIP;
        continue;
      }
      int r, gg, b;
      unpack(sharpRow(y)[x], r, gg, b);
      u[i] = (uint32_t)(r << 16 | gg << 8 | b);
    }
  }
  g.p = -1;
}

// Pulse level for this frame; add[c][m] = what map weight m adds to channel c (composeBase uses it too).
void glowLevels(float T) {
  for (size_t i = 0; i < PH.glows.size(); i++) {
    Glow& g = PH.glows[i];
    const float t = T * PH.spd[FX_GLOW];
    const int p = (int)(255 * PH.amt[FX_GLOW] * std::max(0.0f, .5f + .2f * sinf(t * 1.6f + i * 2.1f) + .1f * sinf(t * 23 + i) * sinf(t * 7)));
    if (p == g.p) continue;
    g.p = p;
    g.dirty = true;
    for (int c = 0; c < 3; c++)
      for (int m = 0; m < 256; m++) g.add[c][m] = (uint16_t)(((PH.col[FX_GLOW][c] * m * p) >> 16) * L.keep >> 8);
  }
}

// Redraws every glow whose level or under changed, straight into base and glass.
void glowDraw() {
  const uint32_t t0 = micros();
  uint32_t px = 0;
  for (Glow& g : PH.glows) {
    if (!g.dirty) continue;
    g.dirty = false;
    Glow* other[MAX_GLOWS];
    int no = 0;
    for (Glow& o : PH.glows)
      if (&o != &g && overlaps(o.box, g.box)) other[no++] = &o;
    lv_area_t a = g.box;
    if (!clip(a)) continue;
    const int n = g.box.x2 - g.box.x1 + 1;
    for (int y = a.y1; y <= a.y2; y++) {
      const int j = y - g.box.y1;
      // Overlapping glows reach past this map's span: then the whole row.
      const int x0 = no ? a.x1 : LV_MAX(a.x1, g.box.x1 + g.span[2 * j]);
      const int x1 = no ? a.x2 : LV_MIN(a.x2, g.box.x1 + g.span[2 * j + 1]);
      if (x0 > x1) continue;
      const uint32_t* u = g.under.data() + (size_t)j * n;
      const uint8_t* m = g.map.data() + (size_t)j * n;
      const uint16_t* s = sharpRow(y);
      uint16_t* b = baseRow(y);
      uint16_t* d = glassRow(y);
      for (int x = x0; x <= x1; x++) {
        const int i = x - g.box.x1;
        const uint32_t v = u[i];
        if (v & UNDER_SKIP) continue;
        int ar = g.add[0][m[i]], ag = g.add[1][m[i]], ab = g.add[2][m[i]];
        for (int k = 0; k < no; k++) {
          const Glow& o = *other[k];
          if (x < o.box.x1 || x > o.box.x2 || y < o.box.y1 || y > o.box.y2) continue;
          const uint8_t mo = o.map[(size_t)(y - o.box.y1) * (o.box.x2 - o.box.x1 + 1) + (x - o.box.x1)];
          ar += o.add[0][mo], ag += o.add[1][mo], ab += o.add[2][mo];
        }
        uint16_t q;
        if (ar | ag | ab)
          q = wallDither565(clamp255((v >> 16 & 255) + ar), clamp255((v >> 8 & 255) + ag), clamp255((v & 255) + ab), x, y);
        else
          q = (v & UNDER_LIT) ? wallDither565(v >> 16 & 255, v >> 8 & 255, v & 255, x, y) : s[x];
        b[x] = q;
        d[x] = q;
      }
      px += x1 - x0 + 1;
    }
    invalidate(a);
  }
  if (!px) return;
  const uint32_t us = micros() - t0;
  s_glowFrames++;
  s_glowUsSum += us;
  s_glowUsMax = std::max(s_glowUsMax, us);
  s_glowPxMax = std::max(s_glowPxMax, px);
}

// Adds colour c * k (0..1) to one glass pixel.
inline void addGlass(int x, int y, const int c[3], float k) {
  if (x < 0 || y < 0 || x >= L.w || y >= L.h || covered(x, y)) return;
  uint16_t& px = glassRow(y)[x];
  int r, g, b;
  unpack(px, r, g, b);
  const int kk = (int)(k * L.keep);
  px = wallDither565(clamp255(r + (c[0] * kk >> 8)), clamp255(g + (c[1] * kk >> 8)), clamp255(b + (c[2] * kk >> 8)), x, y);
}

// A random point between rows y0 and y1 with no tile on it (fromBottom: its column is open at the bottom too);
// false after a few misses.
bool openPoint(float& x, float& y, float y0, float y1, bool fromBottom) {
  for (int i = 0; i < 6; i++) {
    const float tx = rndf() * L.w, ty = y0 + rndf() * (y1 - y0);
    const int ix = (int)tx, iy = (int)ty;
    if (ix >= 0 && ix < L.w && iy >= 0 && iy < L.h && !covered(ix, iy) && (!fromBottom || !covered(ix, L.h - 1))) {
      x = tx;
      y = ty;
      return true;
    }
  }
  return false;
}

void drawSpark(Mote& m) {
  const float f = 1 - m.life / m.max, tx = m.x - m.vx * .05f, ty = m.y - m.vy * .05f, w = m.size * .6f + .6f;
  lv_area_t a = {(int32_t)floorf(std::min(m.x, tx) - w - 1), (int32_t)floorf(std::min(m.y, ty) - w - 1),
                 (int32_t)ceilf(std::max(m.x, tx) + w + 1), (int32_t)ceilf(std::max(m.y, ty) + w + 1)};
  m.drawn = false;
  if (!clip(a) || overTile(a)) return;
  const float sx = m.x - tx, sy = m.y - ty, len2 = std::max(.01f, sx * sx + sy * sy);
  for (int y = a.y1; y <= a.y2; y++)
    for (int x = a.x1; x <= a.x2; x++) {
      const float px = x + .5f - tx, py = y + .5f - ty, t = std::min(1.0f, std::max(0.0f, (px * sx + py * sy) / len2));
      const float ex = px - sx * t, ey = py - sy * t, k = 1 - sqrtf(ex * ex + ey * ey) / w;
      if (k > 0) addGlass(x, y, PH.col[FX_SPARKS], k * f * (.4f + .6f * t));
    }
  m.last = a;
  m.drawn = true;
  invalidate(a);
}

void drawEmber(Mote& m, float T) {
  const float a0 = std::min(1.0f, m.life * 2) * (1 - m.life / m.max) * (.6f + .4f * sinf(T * 5 + m.phase));
  const float R = m.size + .7f;
  lv_area_t a = {(int32_t)floorf(m.x - R), (int32_t)floorf(m.y - R), (int32_t)ceilf(m.x + R), (int32_t)ceilf(m.y + R)};
  m.drawn = false;
  if (!clip(a) || overTile(a)) return;
  for (int y = a.y1; y <= a.y2; y++)
    for (int x = a.x1; x <= a.x2; x++) {
      const float dx = x + .5f - m.x, dy = y + .5f - m.y, k = 1 - sqrtf(dx * dx + dy * dy) / R;
      if (k > 0) addGlass(x, y, PH.col[FX_EMBERS], k * a0);
    }
  m.last = a;
  m.drawn = true;
  invalidate(a);
}

// (2R+1)^2 weights, 255 at the centre falling to 0 at R as (1 - d^2/R^2)^power.
void radialMap(std::vector<uint8_t>& map, int R, int power) {
  const int n = 2 * R + 1;
  map.assign((size_t)n * n, 0);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      const float q = (float)((x - R) * (x - R) + (y - R) * (y - R)) / (R * R);
      if (q >= 1) continue;
      float f = 1 - q, v = f;
      for (int k = 1; k < power; k++) v *= f;
      map[(size_t)y * n + x] = (uint8_t)lrintf(255 * v);
    }
}

// Lattice value noise in 0..1, smooth between the integer points.
float valueNoise(float x, float y, uint32_t seed) {
  const auto h = [seed](int i, int j) {
    uint32_t v = (uint32_t)i * 374761393u + (uint32_t)j * 668265263u + seed * 2246822519u;
    v = (v ^ (v >> 13)) * 1274126177u;
    return (float)((v ^ (v >> 16)) & 0xFFFF) / 65535.0f;
  };
  const int i = (int)floorf(x), j = (int)floorf(y);
  float u = x - i, v = y - j;
  u = u * u * (3 - 2 * u);
  v = v * v * (3 - 2 * v);
  const float a = h(i, j) + (h(i + 1, j) - h(i, j)) * u, c = h(i, j + 1) + (h(i + 1, j + 1) - h(i, j + 1)) * u;
  return a + (c - a) * v;
}

// A smoke puff: a flat oval falling off like radialMap power 2, broken up by three octaves of noise.
void smokeMap(std::vector<uint8_t>& map, int R, uint32_t seed) {
  const int n = 2 * R + 1;
  map.assign((size_t)n * n, 0);
  const float k = 2.4f / R;
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      const float dx = (float)(x - R) / R, dy = (float)(y - R) / (R * .65f), q = dx * dx + dy * dy;
      if (q >= 1) continue;
      const float f = (1 - q) * (1 - q);
      const float nz = .55f * valueNoise(x * k, y * k, seed) + .3f * valueNoise(x * k * 2.1f, y * k * 2.1f, seed + 1) +
                       .15f * valueNoise(x * k * 4.3f, y * k * 4.3f, seed + 2);
      const float v = 255 * f * std::max(0.0f, (nz - .25f) / .75f) * 2.2f;
      map[(size_t)y * n + x] = (uint8_t)lrintf(std::min(255.0f, v));
    }
}

void parseGlows(const char* cfg) {
  PH.glows.clear();
  const char* s = cfg;
  while (*s && (int)PH.glows.size() < MAX_GLOWS) {
    float x, y, r;
    // Bounded: the map is (4.4 r + 1)^2 bytes, r in % of the width (8 % = 130 KB on the 7B).
    if (sscanf(s, "%f,%f,%f", &x, &y, &r) == 3 && r > 0 && r <= 8 && x >= -50 && x <= 150 && y >= -50 &&
        y <= 150) {
      PH.glows.emplace_back();
      Glow& g = PH.glows.back();
      g.x = x * L.w / 100;
      g.y = y * L.h / 100;
      g.r = r * L.w / 100;
      g.p = -1;
      g.dirty = false;
      memset(g.add, 0, sizeof(g.add));
      const int R = (int)ceilf(g.r * 2.2f), n = 2 * R + 1;
      g.box = {(int32_t)g.x - R, (int32_t)g.y - R, (int32_t)g.x + R, (int32_t)g.y + R};
      radialMap(g.map, R, 3);
      g.under.assign((size_t)n * n, UNDER_SKIP);
      g.span.assign((size_t)2 * n, 0);
      for (int j = 0; j < n; j++) {
        int lo = n, hi = -1;
        for (int i = 0; i < n; i++)
          if (g.map[(size_t)j * n + i]) lo = std::min(lo, i), hi = i;
        g.span[2 * j] = (int16_t)lo;
        g.span[2 * j + 1] = (int16_t)hi;
      }
    }
    s = strchr(s, ';');
    if (!s) break;
    s++;
  }
}

void puffBox(Puff& p) {
  const int R = (int)ceilf(p.r), cx = (int)lrintf(p.x), cy = (int)lrintf(p.y);
  p.box = {cx - R, cy - R, cx + R, cy + R};
}

// Breathing between 10 and 20 % of full colour at 100 %.
int puffAlpha(const Puff& p, float T) {
  return (int)(255 * PH.amt[FX_SMOKE] * (.15f + .05f * sinf(T * PH.spd[FX_SMOKE] * .4f + p.phase)));
}

void photoStop();

// 6-14 s between glitches at 100 %.
uint32_t glitchGap() { return (uint32_t)((6000 + rnd() % 8000) / PH.spd[FX_GLITCH]); }

void photoFree() {
  heap_caps_free(PH.base);
  PH.base = nullptr;
  PH.glows.clear();
  for (Puff& p : PH.puffs) p.map.clear();
}

bool photoStart(uint32_t ms) {
  photoStop();
  // Same picture and settings on another page: base and maps still hold, only the glows go in again.
  const WallFx& fx = wallPhotoFx();
  if (PH.base && PH.gen == wallGeneration() && PH.w == L.w && PH.h == L.h && PH.cfg == fx) {
    PH.lastMs = ms;
    for (Puff& p : PH.puffs) p.at = ms;
    // The glass went back to the plain picture: everything in base goes in again, after any queued work.
    for (Glow& g : PH.glows) glowUnder(g);
    for (Puff& p : PH.puffs)
      if (p.r > 0) queueCompose(p.box);
    return true;
  }
  photoFree();
  PH.base = (uint16_t*)heap_caps_malloc((size_t)L.w * L.h * 2, MALLOC_CAP_SPIRAM);
  if (!PH.base) return false;
  PH.gen = wallGeneration();
  PH.w = L.w;
  PH.h = L.h;
  for (int y = 0; y < L.h; y++) memcpy(baseRow(y), sharpRow(y), L.w * 2);
  PH.cfg = fx;
  PH.fx = fx.layers;
  for (int i = 0; i < WALL_FX_COLORS; i++)
    for (int k = 0; k < 3; k++) PH.col[i][k] = fx.color[i] >> (16 - 8 * k) & 255;
  for (int i = 0; i < WALL_FX_N; i++) {
    PH.amt[i] = fx.amount[i] / 100.0f;
    PH.spd[i] = fx.speed[i] / 100.0f;
  }
  parseGlows(PH.cfg.glow);
  const float m = std::min(L.w, L.h) / 600.0f;
  for (Puff& p : PH.puffs) {
    p.r = (PH.fx & PFX_SMOKE) ? (55 + rndf() * 40) * m : 0;
    if (p.r > 0) smokeMap(p.map, (int)ceilf(p.r), rnd());
    if (!openPoint(p.x, p.y, L.h * .1f, L.h * .9f, false)) {
      p.x = rndf() * L.w;
      p.y = L.h * (.15f + .8f * rndf());
    }
    p.vx = (5 + rndf() * 9) * m * PH.spd[FX_SMOKE] * (rnd() & 1 ? 1 : -1);
    p.phase = rndf() * 6.283f;
    p.a = covered((int)std::min(std::max(p.x, 0.0f), L.w - 1.0f), (int)std::min(std::max(p.y, 0.0f), L.h - 1.0f))
              ? 0 : puffAlpha(p, ms / 1000.0f);
    p.at = ms;
    puffBox(p);
  }
  PH.sparks.clear();
  PH.embers.clear();
  PH.nSlices = 0;
  PH.glitchAt = ms + glitchGap();
  PH.glitchEnd = 0;
  PH.lastMs = ms;
  clearCompose();
  for (Glow& g : PH.glows) glowUnder(g);
  for (Puff& p : PH.puffs)
    if (p.r > 0) queueCompose(p.box);
  return true;
}

void photoFrame(uint32_t ms) {
  const float dt = std::min(.1f, (ms - PH.lastMs) / 1000.0f), T = ms / 1000.0f, m = std::min(L.w, L.h) / 600.0f;
  PH.lastMs = ms;
  // Fast layer off first, so the slow layer and the new positions draw on a clean picture.
  for (Mote& s : PH.sparks)
    if (s.drawn) restoreFromBase(s.last);
  for (Mote& e : PH.embers)
    if (e.drawn) restoreFromBase(e.last);
  for (int i = 0; i < PH.nSlices; i++) restoreFromBase(PH.slices[i]);
  PH.nSlices = 0;
  // Slow layer: one smoke puff per turn, once the last update is composed. Glows redraw every frame.
  const bool glows = (PH.fx & PFX_GLOW) && !PH.glows.empty();
  if (glows) glowLevels(T);
  if (PH.jobs.empty() && (PH.fx & PFX_SMOKE)) {
    Puff& p = PH.puffs[PH.puffTurn++ % PUFFS];
    const float pdt = (ms - p.at) / 1000.0f;
    p.at = ms;
    lv_area_t old = p.box;
    // A puff gets only a few turns a second: at most 1 px and 4 alpha steps (about 3 colour levels) each, else it jumps.
    const auto lim = [](float v, float k) { return v > k ? k : v < -k ? -k : v; };
    p.x += lim(p.vx * pdt, 1);
    const float t = T * PH.spd[FX_SMOKE];
    p.y += lim(sinf(t * .3f + p.phase) * 6 * m * PH.spd[FX_SMOKE] * pdt, .5f);
    // Under a tile or off screen it fades out and comes back in an open spot, so it stays seen.
    const int cx = (int)p.x, cy = (int)p.y;
    const bool hidden = cx < 0 || cy < 0 || cx >= L.w || cy >= L.h || covered(cx, cy);
    p.a += (int)lim((float)((hidden ? 0 : puffAlpha(p, T)) - p.a), 4);
    if (hidden && p.a <= 0 && openPoint(p.x, p.y, L.h * .1f, L.h * .9f, false)) {
      p.a = 0;
      p.vx = -p.vx;
    }
    puffBox(p);
    if (overlaps(old, p.box)) {
      queueCompose({LV_MIN(old.x1, p.box.x1), LV_MIN(old.y1, p.box.y1), LV_MAX(old.x2, p.box.x2), LV_MAX(old.y2, p.box.y2)});
    } else {
      queueCompose(old);
      queueCompose(p.box);
    }
  }
  runCompose(COMPOSE_BUDGET_US);
  if (glows) glowDraw();
  // Sparks: short magenta streaks in bursts; embers: blue dots rising from the bottom.
  const float sv = PH.spd[FX_SPARKS], ev = PH.spd[FX_EMBERS];
  if ((PH.fx & PFX_SPARKS) && rndf() < dt * 3 * PH.amt[FX_SPARKS]) {
    float bx, by;
    if (openPoint(bx, by, L.h * .3f, L.h * .95f, false))
      for (int n = 1 + rnd() % 4; n > 0 && (int)PH.sparks.size() < MAX_SPARKS * PH.amt[FX_SPARKS]; n--) {
        const float a = rndf() * 6.283f, v = (60 + rndf() * 160) * m * sv;
        PH.sparks.push_back({bx, by, cosf(a) * v, sinf(a) * v - 30 * m * sv, 0, (.5f + rndf() * .7f) / sv, 1 + rndf() * 2 * m, 0,
                             {}, false});
      }
  }
  float ex, ey;
  if ((PH.fx & PFX_EMBERS) && rndf() < dt * 6 * PH.amt[FX_EMBERS] && (int)PH.embers.size() < MAX_EMBERS * PH.amt[FX_EMBERS] &&
      openPoint(ex, ey, L.h * .5f, L.h - 1.0f, true))
    PH.embers.push_back({ex, (float)L.h + 3, (rndf() - .5f) * 12 * m * ev, -(18 + rndf() * 40) * m * ev, 0,
                         (5 + rndf() * 6) / ev, (.8f + rndf() * 1.6f) * m, rndf() * 6.283f, {}, false});
  for (size_t i = 0; i < PH.sparks.size();) {
    Mote& s = PH.sparks[i];
    s.life += dt;
    if (s.life >= s.max || !(PH.fx & PFX_SPARKS)) {
      PH.sparks.erase(PH.sparks.begin() + i);
      continue;
    }
    s.vy += 60 * m * sv * sv * dt;
    s.vx *= .98f;
    s.x += s.vx * dt;
    s.y += s.vy * dt;
    drawSpark(s);
    i++;
  }
  for (size_t i = 0; i < PH.embers.size();) {
    Mote& e = PH.embers[i];
    e.life += dt;
    if (e.life >= e.max || e.y < -4 || !(PH.fx & PFX_EMBERS)) {
      PH.embers.erase(PH.embers.begin() + i);
      continue;
    }
    e.x += (e.vx + sinf(T * 1.5f * ev + e.phase) * 10 * m * ev) * dt;
    e.y += e.vy * dt;
    drawEmber(e, T);
    i++;
  }
  // Glitch: for about 140 ms, a few rows of the picture slide sideways with a colour cast.
  if ((PH.fx & PFX_GLITCH) && (int32_t)(ms - PH.glitchAt) >= 0) {
    if (!PH.glitchEnd) PH.glitchEnd = ms + 140;
    if ((int32_t)(ms - PH.glitchEnd) >= 0) {
      PH.glitchEnd = 0;
      PH.glitchAt = ms + glitchGap();
    } else {
      const int n = std::max(1, std::min(MAX_SLICES, (int)lrintf(SLICES * PH.amt[FX_GLITCH])));
      for (int i = 0; i < n; i++) {
        const int h = (4 + rnd() % 22) * m, y0 = rnd() % std::max(1, L.h - h), dx = ((int)(rnd() % 37) - 18) * m;
        const int tint = rnd() & 1;
        // pack(unpack(q) + cast) per channel as tables: same result, a fraction of the work.
        static uint16_t lut[2][3][64];
        static bool lutReady = false;
        if (!lutReady) {
          const int add[2][3] = {{0, 30, 45}, {45, 0, 30}};
          for (int t = 0; t < 2; t++)
            for (int v = 0; v < 64; v++) {
              const int r = (v & 31) << 3 | (v & 31) >> 2, g = v << 2 | v >> 4;
              lut[t][0][v] = (uint16_t)(pack(r + add[t][0], 0, 0) & 0xF800);
              lut[t][1][v] = (uint16_t)(pack(0, g + add[t][1], 0) & 0x07E0);
              lut[t][2][v] = (uint16_t)(pack(0, 0, r + add[t][2]) & 0x001F);
            }
          lutReady = true;
        }
        const uint16_t(&lr)[64] = lut[tint][0], (&lg)[64] = lut[tint][1], (&lb)[64] = lut[tint][2];
        lv_area_t a = {0, y0, L.w - 1, y0 + h - 1};
        if (!clip(a)) continue;
        const size_t from = s_dirty.size();
        gapRects(a, s_dirty);
        for (size_t k = from; k < s_dirty.size(); k++) {
          const lv_area_t& o = s_dirty[k];
          for (int y = o.y1; y <= o.y2; y++) {
            const uint16_t* s = baseRow(y);
            uint16_t* d = glassRow(y);
            for (int x = o.x1; x <= o.x2; x++) {
              const uint16_t q = s[std::min(L.w - 1, std::max(0, x - dx))];
              d[x] = lr[q >> 11] | lg[q >> 5 & 63] | lb[q & 31];
            }
          }
        }
        PH.slices[PH.nSlices++] = a;
      }
    }
  }
}

// Ends the moving layer; base and maps stay for the next page (photoFree drops them).
// Pending slow-layer work stays queued: the base may hold half of it, the next start finishes it.
void photoStop() {
  PH.sparks.clear();
  PH.embers.clear();
  PH.nSlices = 0;
}

// ---- state ----

void restoreAll() {
  if (L.scene == SCENE_PHOTO && PH.base) {
    // Only where something was drawn; base keeps its glow and smoke for the next start.
    const auto back = [](lv_area_t a) {
      if (!clip(a)) return;
      restoreArea(a);
      invalidate(a);
    };
    for (const Glow& g : PH.glows) back(g.box);
    for (const lv_area_t& a : PH.shown) back(a);
    for (const Puff& p : PH.puffs)
      if (p.r > 0) back(p.box);
    for (Mote& m : PH.sparks)
      if (m.drawn) back(m.last), m.drawn = false;
    for (Mote& m : PH.embers)
      if (m.drawn) back(m.last), m.drawn = false;
    for (int i = 0; i < PH.nSlices; i++) back(PH.slices[i]);
    PH.nSlices = 0;
  }
  if (L.waterDrawn) {
    drawWater(0, 0);
    invalidateWater();
  }
  restoreStars();
  if (L.met.drawn) {
    restoreArea(L.met.last);
    invalidate(L.met.last);
  }
  L.met = {};
  L.waterDrawn = false;
}

// The page still shows the bake these details were drawn into.
bool stillOurs() {
  if (L.page < 0 || L.page >= s_count) return false;
  Page& p = s_pages[L.page];
  return p.root && p.glass == L.glass && wallGeneration() == L.gen && wallSharp() &&
         lv_obj_get_style_bg_image_src(p.root, LV_PART_MAIN) == p.glass;
}

uint32_t s_stopUs = 0, s_startUs = 0;  // bench: last stop / photo start

void stop() {
  const uint32_t t0 = micros();
  if (stillOurs() && L.mask) {
    restoreAll();
    flushDirty();
    lv_image_cache_drop(L.glass);
    s_animPainted = true;
  }
  s_dirty.clear();
  photoStop();
  L.page = -1;
  L.glass = nullptr;
  L.stars.clear();
  L.met = {};
  L.waterDrawn = false;
  L.key.clear();
  s_stopUs = std::max(s_stopUs, micros() - t0);
}

}  // namespace

void liveTick() {
  if (!s_animDue) return;
  const uint32_t ms = s_animMs;
  const uint8_t pfx = wallPhotoFx().layers;
  const bool showing = (s_fx || pfx) && s_theme == THEME_GLASS && getScreenState() == SCREEN_DECK && tilesShowing() &&
                       sh.active >= 0 && sh.active < s_count;
  ArtTime at;
  int dim = 0;
  int scene = showing ? wallLiveScene(at, dim) : -1;
  if (scene >= 0 && !s_fx) scene = -1;
  if (scene < 0 && showing && pfx && wallPhotoLive(dim)) scene = SCENE_PHOTO;
  if (scene < 0) {
    if (L.page >= 0 && (!showing || !stillOurs() || L.scene == SCENE_PHOTO)) stop();
    // A swipe also lands here: keep base for the next page unless the picture or the setting went.
    if (L.page < 0 && PH.base && (!pfx || PH.gen != wallGeneration())) photoFree();
    return;
  }
  Page& p = s_pages[sh.active];
  const bool ready = p.root && p.grid && p.glass && !p.wallBake && !p.glassKey.empty() && !glassBakeRunning() &&
                     lv_obj_get_style_bg_image_src(p.root, LV_PART_MAIN) == p.glass && wallSharp() &&
                     wallSharp()->header.w == p.glass->header.w && wallSharp()->header.h == p.glass->header.h;
  const bool photoChanged = scene == SCENE_PHOTO && PH.cfg != wallPhotoFx();
  if (L.page >= 0 && (L.page != sh.active || !stillOurs() || L.scene != scene || !ready || photoChanged)) stop();
  if (!ready) return;
  if (L.page >= 0 && (L.key != p.glassKey || headMoved(p))) {
    // Tiles came or went: back to the plain picture on the new layout, then start over.
    if (!buildMask(p)) return;
    restoreAll();
    flushDirty();
    s_animPainted = true;
    L.page = -1;
  }
  if (ms - L.lastMs < s_everyMs - 4u) return;
  L.lastMs = ms;
  const uint32_t t0 = micros();
  s_areas = s_px = 0;
  if (L.page < 0) {
    for (int i = 0; i <= 256; i++) s_win[i] = (int16_t)lrintf(128 + 128 * cosf((float)M_PI * i / 256));
    L.page = sh.active;
    L.glass = p.glass;
    L.gen = wallGeneration();
    L.scene = scene;
    L.w = p.glass->header.w;
    L.h = p.glass->header.h;
    L.keep = (100 - dim) * 256 / 100;
    L.key = p.glassKey;
    if (!buildMask(p)) {
      L.page = -1;
      return;
    }
    if (scene == SCENE_PHOTO) {
      const uint32_t ts = micros();
      const bool okStart = photoStart(ms);
      s_startUs = std::max(s_startUs, micros() - ts);
      if (!okStart) {
        L.page = -1;
        return;
      }
      flushDirty();
      lv_image_cache_drop(L.glass);
      s_animPainted = true;
      Serial.printf("Deck: photo effects on page %d, fx %u, %d glows, %u ms\n", L.page, pfx, (int)PH.glows.size(),
                    (unsigned)((micros() - t0) / 1000));
      return;
    }
    artLive(scene, L.w, L.h, at, L.art);
    findStars();
    L.nextMeteor = ms + 2000 + rnd() % 3000;
    Serial.printf("Deck: live details on page %d, scene %d, %d stars, night %.2f, %u ms\n", L.page, scene,
                  (int)L.stars.size(), L.art.night, (unsigned)((micros() - t0) / 1000));
  }
  if (L.scene == SCENE_PHOTO) {
    photoFrame(ms);
    L.frame++;
  } else {
  // Water and stars take turns: each at half the frame rate, a frame does one.
  const bool waterTurn = !(L.frame++ & 1);
  if ((s_fx & FX_WATER) && L.art.horizon > 0) {
    if (waterTurn) {
      drawWater(ms, 1);
      invalidateWater();
      L.waterDrawn = true;
    }
  } else if (L.waterDrawn) {
    drawWater(0, 0);
    invalidateWater();
    L.waterDrawn = false;
  }
  if ((s_fx & FX_STARS) && !waterTurn) drawStars(ms);
  if ((s_fx & FX_METEOR) && L.art.night > .5f && !L.met.on && (int32_t)(ms - L.nextMeteor) >= 0) startMeteor(ms);
  if (L.met.on) {
    drawMeteor(ms);
    if (!L.met.on) L.nextMeteor = ms + 1000u * (s_meteorMin + rnd() % (s_meteorMax - s_meteorMin + 1));
  }
  }
  flushDirty();
  if (s_areas) {
    lv_image_cache_drop(L.glass);
    s_animPainted = true;
    s_sparkPaintMs = millis();
  }
  const uint32_t us = micros() - t0;
  s_liveFrames++;
  s_usSum += us;
  s_usMax = std::max(s_usMax, us);
  s_areasMax = std::max(s_areasMax, s_areas);
  s_pxMax = std::max(s_pxMax, s_px);
}

}  // namespace deckui

using namespace deckui;

void deckLiveJson(JsonObject o) {
  o["fx"] = s_fx | s_bench << 3;
  o["every_ms"] = s_everyMs;
  o["meteor_min_s"] = s_meteorMin;
  o["meteor_max_s"] = s_meteorMax;
  o["page"] = L.page;
  o["scene"] = L.scene;
  o["night"] = L.art.night;
  o["stars"] = (int)L.stars.size();
  o["rects"] = (int)L.rects.size();
  o["frames"] = s_liveFrames;
  o["us_avg"] = s_liveFrames ? s_usSum / s_liveFrames : 0;
  o["us_max"] = s_usMax;
  o["areas_max"] = s_areasMax;
  o["px_max"] = s_pxMax;
  o["stop_us_max"] = s_stopUs;
  o["start_us_max"] = s_startUs;
  o["direct_areas"] = s_directAreas;
  o["glow_frames"] = s_glowFrames;
  o["glow_us_avg"] = s_glowFrames ? s_glowUsSum / s_glowFrames : 0;
  o["glow_us_max"] = s_glowUsMax;
  o["glow_px"] = s_glowPxMax;
  s_glowFrames = s_glowUsSum = s_glowUsMax = s_glowPxMax = 0;
  s_directAreas = 0;
  s_stopUs = s_startUs = 0;
  s_liveFrames = s_usSum = s_usMax = s_areasMax = s_pxMax = 0;
}

void deckLiveSet(int fx, int everyMs, int meteorMin, int meteorMax) {
  if (fx >= 0) s_fx = fx & 7;
  if (fx >= 0) s_bench = fx >> 3 & 3;
  if (everyMs >= 16) s_everyMs = everyMs;
  if (meteorMin > 0) s_meteorMin = meteorMin;
  if (meteorMax >= s_meteorMin) s_meteorMax = meteorMax;
  stop();
}
