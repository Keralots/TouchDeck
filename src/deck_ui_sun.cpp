// Sunrise, sunset ("sun") and the moon's phase ("moon") for clock and weather
// tiles, worked out on the deck.
#include <math.h>
#include <string.h>

#include "deck_ui_int.h"

namespace deckui {

constexpr uint32_t C_SUN = 0xFFC533;  // the weather icons' sun

// Days since 1970-01-01 of a civil date (H. Hinnant's algorithm).
static int32_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int32_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}

// Low precision solar position (Astronomical Almanac), the same as the live wallpapers.
static bool sunEvents(int32_t day, float lat, float lon, time_t& rise, time_t& set) {
  const double rad = M_PI / 180, n = day - 10957.5 + 0.5 - lon / 360.0;  // J2000 days at local noon
  const double g = (357.529 + 0.98560028 * n) * rad, q = 280.459 + 0.98564736 * n;
  const double lam = (q + 1.915 * sin(g) + 0.020 * sin(2 * g)) * rad, eps = 23.439 * rad;
  const double dec = asin(sin(eps) * sin(lam)), ra = atan2(cos(eps) * sin(lam), cos(lam)) / rad;
  const double eot = remainder(q - ra, 360.0);
  const double c = (sin(-0.833 * rad) - sin(lat * rad) * sin(dec)) / (cos(lat * rad) * cos(dec));
  if (!(c > -1 && c < 1)) return false;
  const double noon = 43200 - (lon + eot) * 240, half = acos(c) / rad * 240;  // seconds into the UTC day
  rise = (time_t)day * 86400 + (time_t)lround(noon - half);
  set = (time_t)day * 86400 + (time_t)lround(noon + half);
  return true;
}

// The moon's lit fraction and whether it grows (Meeus, ch. 48, low precision).
static void moonPhase(time_t now, float& lit, bool& waxing) {
  const double rad = M_PI / 180, T = (now / 86400.0 - 10957.5) / 36525;
  const double D = 297.8501921 + 445267.1114034 * T, M = 357.5291092 + 35999.0502909 * T;
  const double Mp = 134.9633964 + 477198.8675055 * T;
  const double i = 180 - remainder(D, 360.0) - 6.289 * sin(Mp * rad) + 2.100 * sin(M * rad) -
                   1.274 * sin((2 * D - Mp) * rad) - 0.658 * sin(2 * D * rad) - 0.214 * sin(2 * Mp * rad) -
                   0.110 * sin(D * rad);
  lit = (float)((1 + cos(i * rad)) / 2);
  waxing = remainder(D, 360.0) > 0;
}

struct SkyCache {
  time_t minute = -1;
  float lat, lon;
  bool sun, moon;
  char rise[8], set[8];
  float lit;
  bool waxing, south;
  char pct[6];
  uint32_t key;
};
static SkyCache s_sky;

static void hm(time_t t, char* out, bool h24) {
  t += 30;  // to the nearest minute
  struct tm lt;
  localtime_r(&t, &lt);
  snprintf(out, 8, "%d:%02d", h24 ? lt.tm_hour : (lt.tm_hour + 11) % 12 + 1, lt.tm_min);
}

static uint32_t fnv(uint32_t k, const char* s) {
  for (; *s; s++) k = (k ^ (uint8_t)*s) * 16777619u;
  return k;
}

// Once a minute, or for a new place or time zone (it comes with WiFi, after the time):
// the time zone rules are slow.
static const SkyCache& skyNow() {
  SkyCache& s = s_sky;
  static char tz[64];
  const time_t now = time(nullptr);
  const char* z = getenv("TZ");
  if (!z) z = "";
  float lat, lon;
  const bool place = weatherPlace(lat, lon);
  if (now / 60 == s.minute && lat == s.lat && lon == s.lon && !strcmp(z, tz)) return s;
  s.minute = now / 60;
  s.lat = lat;
  s.lon = lon;
  strlcpy(tz, z, sizeof(tz));
  s.sun = s.moon = false;
  s.key = 0;
  if (now < 1609459200) return s;
  s.moon = true;
  moonPhase(now, s.lit, s.waxing);
  s.south = place && lat < 0;  // the moon seen upside down
  snprintf(s.pct, sizeof(s.pct), "%d%%", (int)lroundf(s.lit * 100));
  if (place) {
    struct tm lt;
    localtime_r(&now, &lt);
    const int32_t day = daysFromCivil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
    const bool h24 = netSettings.use24h;
    time_t rise, set;
    s.sun = sunEvents(day, lat, lon, rise, set);
    if (s.sun) {
      hm(rise, s.rise, h24);
      hm(set, s.set, h24);
    }
  }
  uint32_t k = fnv(2166136261u, s.pct) ^ (s.waxing ? 0x55u : 0xAAu) ^ (s.south ? 0x1000u : 0);
  if (s.sun) k = fnv(fnv(k, s.rise), s.set);
  s.key = k | 1;
  return s;
}

bool sunToday(char rise[8], char set[8]) {
  const SkyCache& s = skyNow();
  if (!s.sun) return false;
  memcpy(rise, s.rise, 8);
  memcpy(set, s.set, 8);
  return true;
}

bool moonToday(char pct[6]) {
  const SkyCache& s = skyNow();
  if (!s.moon) return false;
  memcpy(pct, s.pct, 6);
  return true;
}

uint32_t sunKey() { return skyNow().key; }

// The marks are a square of the line height before the text.
int sunMarkW(const lv_font_t* f, const char* hm) { return lineH(f) + 4 + textW(hm, f); }
int moonMarkW(const lv_font_t* f, const char* pct) { return lineH(f) + (pct ? 4 + textW(pct, f) : 0); }

// Half a sun on the horizon, an arrow over it pointing up (sunrise) or down, then the time.
void drawSunMark(lv_layer_t* L, const lv_font_t* f, int x, int y, bool up, const char* hm, lv_color_t text,
                 lv_opa_t opa) {
  const int s = lineH(f), by = y + s - f->base_line - 1;  // the text's baseline row
  const int r = LV_MAX(3, s * 3 / 10), cx = x + s / 2;
  lv_draw_arc_dsc_t a;
  lv_draw_arc_dsc_init(&a);
  a.color = lv_color_hex(C_SUN);
  a.opa = LV_OPA_90;
  a.center = {cx, by};
  a.radius = (uint16_t)r;
  a.width = r;
  a.start_angle = 180;
  a.end_angle = 360;
  lv_draw_arc(L, &a);
  lv_draw_rect_dsc_t h;
  lv_draw_rect_dsc_init(&h);
  h.bg_color = text;
  h.bg_opa = opa;
  const lv_area_t line = {x, by + 1, x + s - 1, by + 1};
  lv_draw_rect(L, &h, &line);
  const int aw = LV_MAX(2, s / 6), top = by - r - 2 - aw;  // arrow: aw high, 2 aw wide
  lv_draw_triangle_dsc_t t;
  lv_draw_triangle_dsc_init(&t);
  t.color = text;
  t.opa = opa;
  t.p[0].x = cx;
  t.p[0].y = up ? top : top + aw;
  t.p[1].x = cx - aw;
  t.p[1].y = up ? top + aw : top;
  t.p[2].x = cx + aw;
  t.p[2].y = up ? top + aw : top;
  lv_draw_triangle(L, &t);
  lv_draw_label_dsc_t d;
  lv_draw_label_dsc_init(&d);
  d.text = hm;
  d.text_local = 1;
  d.font = f;
  d.color = text;
  d.opa = opa;
  const int tx = x + s + 4;
  const lv_area_t ta = {tx, y, tx + textW(hm, f) + 1, y + s - 1};
  lv_draw_label(L, &d, &ta);
}

// The moon as an A8 image, lit part full and the dark part faint, per size.
// A draw task may still use an image after the call that queued it, so a
// replaced image is kept until the next change (hours later).
struct MoonImg {
  int d;
  uint32_t key;
  lv_draw_buf_t *buf, *old;
};
static MoonImg s_moon[3];

static const lv_draw_buf_t* moonImage(int d, const SkyCache& s) {
  MoonImg* m = nullptr;
  for (MoonImg& e : s_moon)
    if (e.d == d) m = &e;
  if (!m) {
    m = &s_moon[0];
    for (MoonImg& e : s_moon)
      if (!e.d) m = &e;
    m->d = d;
    m->key = 0;
  }
  const uint32_t key = (uint32_t)lroundf(s.lit * 1000) * 4 + s.waxing * 2 + s.south + 1;
  if (m->buf && m->key == key) return m->buf;
  lv_draw_buf_t* b = lv_draw_buf_create(d, d, LV_COLOR_FORMAT_A8, 0);
  if (!b) return m->buf;
  // Lit beyond the terminator, an ellipse k wide: right side while waxing (north).
  const float R = d / 2.0f, k = 1 - 2 * s.lit;
  const bool right = s.waxing != s.south;
  for (int y = 0; y < d; y++) {
    uint8_t* row = b->data + y * b->header.stride;
    for (int x = 0; x < d; x++) {
      int lit = 0, dark = 0;
      for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
          const float u = (x + (sx + 0.5f) / 4 - R) / R, v = (y + (sy + 0.5f) / 4 - R) / R;
          const float r2 = u * u + v * v;
          if (r2 > 1) continue;
          const float t = k * sqrtf(1 - v * v);
          if (right ? u > t : u < -t) lit++;
          else dark++;
        }
      row[x] = (uint8_t)((lit * 255 + dark * 60) / 16);
    }
  }
  if (m->old) lv_draw_buf_destroy(m->old);
  m->old = m->buf;
  m->buf = b;
  m->key = key;
  return b;
}

// The moon as it is now on a disc about the digits' height, then "74%" when pct is given.
void drawMoonMark(lv_layer_t* L, const lv_font_t* f, int x, int y, bool pct, lv_color_t text, lv_opa_t opa) {
  const SkyCache& s = skyNow();
  if (!s.moon) return;
  int top, h;
  digitInk(f, top, h);
  const int sq = lineH(f), d = LV_MAX(7, h * 11 / 10);
  const lv_draw_buf_t* b = moonImage(d, s);
  if (!b) return;
  const int ix = x + (sq - d) / 2, iy = y + top + (h - d) / 2;
  lv_draw_image_dsc_t m;
  lv_draw_image_dsc_init(&m);
  m.src = b;
  m.recolor = text;
  m.recolor_opa = LV_OPA_COVER;
  m.opa = LV_MAX(opa, LV_OPA_90);  // the disc as strong as the sun icon, the text as given
  const lv_area_t a = {ix, iy, ix + d - 1, iy + d - 1};
  lv_draw_image(L, &m, &a);
  if (!pct) return;
  lv_draw_label_dsc_t t;
  lv_draw_label_dsc_init(&t);
  t.text = s.pct;
  t.text_local = 1;
  t.font = f;
  t.color = text;
  t.opa = opa;
  const int tx = x + sq + 4;
  const lv_area_t ta = {tx, y, tx + textW(s.pct, f) + 1, y + sq - 1};
  lv_draw_label(L, &t, &ta);
}

}  // namespace deckui
