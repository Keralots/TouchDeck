// Sunrise and sunset for clock and weather tiles ("sun"), worked out on the deck.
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

struct SunCache {
  time_t minute = -1;
  float lat, lon;
  bool ok;
  char rise[8], set[8];
  uint32_t key;
};
static SunCache s_sun;

static void hm(time_t t, char* out, bool h24) {
  t += 30;  // to the nearest minute
  struct tm lt;
  localtime_r(&t, &lt);
  snprintf(out, 8, "%d:%02d", h24 ? lt.tm_hour : (lt.tm_hour + 11) % 12 + 1, lt.tm_min);
}

// Once a minute, or for a new place or time zone (it comes with WiFi, after the time):
// the time zone rules are slow.
static const SunCache& sunNow() {
  SunCache& s = s_sun;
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
  if (now < 1609459200 || !place) {
    s.ok = false;
    s.key = 0;
    return s;
  }
  struct tm lt;
  localtime_r(&now, &lt);
  const int32_t day = daysFromCivil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
  const bool h24 = netSettings.use24h;
  time_t rise, set;
  s.ok = sunEvents(day, lat, lon, rise, set);
  if (!s.ok) {
    s.key = 1;  // drawn as nothing
    return s;
  }
  hm(rise, s.rise, h24);
  hm(set, s.set, h24);
  uint32_t k = 2166136261u;
  for (const char* p : {s.rise, s.set})
    for (; *p; p++) k = (k ^ (uint8_t)*p) * 16777619u;
  s.key = k | 2;
  return s;
}

bool sunToday(char rise[8], char set[8]) {
  const SunCache& s = sunNow();
  if (!s.ok) return false;
  memcpy(rise, s.rise, 8);
  memcpy(set, s.set, 8);
  return true;
}

uint32_t sunKey() { return sunNow().key; }

// The mark is a square of the line height before the text.
int sunMarkW(const lv_font_t* f, const char* hm) { return lineH(f) + 4 + textW(hm, f); }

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

}  // namespace deckui
