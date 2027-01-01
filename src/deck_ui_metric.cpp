// Deck UI: PC metric tiles, gliding charts and sensor rows.
#include "deck_ui_int.h"
#include "device_metrics.h"

namespace deckui {

// --- PC metric charts -----------------------------------------------------------------
constexpr float SPARK_LINE = 2.0f;  // line thickness, px
constexpr float SPARK_EASE_MS = 250.0f;
constexpr int SPARK_MAX_W = MAX_DIM;  // a full-width chart

constexpr float SPARK_SYNC_MS = 1500.0f;
// The glide trails the packet clock by this much (samples), so a late packet
// never finds it waiting at the newest sample.
constexpr float SPARK_LAG = 0.2f;
constexpr int SPARK_SPAN = PC_HISTORY_LEN - 3;  // sample intervals across the chart, room for the lag

uint32_t s_sparkPaintMs = 0;  // last glide frame of the shown page

void sparkFree(Spark* s) {
  if (!s) return;
  if (s->buf) lv_draw_buf_destroy(s->buf);
  lv_free(s);
}

// Catmull-Rom between samples, clamped to the four neighbours so it never
// overshoots the data (a percentage below zero).
float sparkAt(const Spark& s, float fi) {
  const int n = s.n;
  int i1 = (int)fi;
  i1 = i1 < 0 ? 0 : i1 > n - 1 ? n - 1 : i1;
  const float t = fi - (float)i1;
  const float p0 = s.v[i1 > 0 ? i1 - 1 : 0], p1 = s.v[i1];
  const float p2 = s.v[i1 + 1 < n ? i1 + 1 : n - 1], p3 = s.v[i1 + 2 < n ? i1 + 2 : n - 1];
  const float v = 0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t +
                          (3.0f * p1 - p0 - 3.0f * p2 + p3) * t * t * t);
  const float lo = std::min(std::min(p0, p1), std::min(p2, p3));
  const float hi = std::max(std::max(p0, p1), std::max(p2, p3));
  return v < lo ? lo : v > hi ? hi : v;
}

// Segment i runs from vertex i to i + 1; lo / hi: the y band it can reach.
struct SparkSeg {
  float ay, dy, inv, lo, hi;
  bool ok;
};

// sparkPaint scratch, once, in PSRAM: internal RAM is what WiFi buffers need.
struct SparkScratch {
  float ys[SPARK_MAX_W];
  SparkSeg seg[SPARK_MAX_W];
  int16_t cy0[SPARK_MAX_W], cy1[SPARK_MAX_W];
};
SparkScratch* s_sparkScratch = nullptr;

// Each pixel near the line gets alpha from its distance to the line, so steep
// spikes get smooth sides too. The line has a vertex per column.
void sparkPaint(Spark& s, float right) {
  lv_draw_buf_t* b = s.buf;
  const int w = b->header.w, h = b->header.h;
  for (int y = 0; y < h; y++) memset(b->data + y * b->header.stride, 0, w);
  if (s.n < 2 || !(s.viewHi > s.viewLo)) return;
  if (!s_sparkScratch) s_sparkScratch = (SparkScratch*)lv_malloc(sizeof(SparkScratch));
  if (!s_sparkScratch) return;
  float* ys = s_sparkScratch->ys;
  SparkSeg* seg = s_sparkScratch->seg;
  int16_t* cy0 = s_sparkScratch->cy0;
  int16_t* cy1 = s_sparkScratch->cy1;
  const float step = (float)SPARK_SPAN / (float)(w - 1);
  const float m = SPARK_LINE / 2 + 0.5f;
  const float k = ((float)h - 2 * m) / (s.viewHi - s.viewLo);
  for (int x = 0; x < w; x++) {
    const float fi = right - (float)(w - 1 - x) * step;
    ys[x] = fi < 0 ? NAN : m + (s.viewHi - sparkAt(s, fi)) * k;
  }
  // Pixels of column x can only be reached by segments x - 2 .. x + 1, and
  // only by the part of the line within rad of the column. Rows are written
  // in order: PSRAM hates column strides.
  const float rad = SPARK_LINE / 2 + 0.5f;  // full alpha within half a pixel of the stroke
  for (int i = 0; i + 1 < w; i++) {
    SparkSeg& g = seg[i];
    g.ok = !isnan(ys[i]) && !isnan(ys[i + 1]);
    g.ay = ys[i];
    g.dy = ys[i + 1] - ys[i];
    g.inv = 1.0f / (1.0f + g.dy * g.dy);
    g.lo = std::min(ys[i], ys[i + 1]) - rad;
    g.hi = std::max(ys[i], ys[i + 1]) + rad;
  }
  int yMin = h, yMax = -1;
  for (int x = 0; x < w; x++) {
    float top = INFINITY, bot = -INFINITY;
    auto take = [&](float v) {
      if (isnan(v)) return;
      top = std::min(top, v);
      bot = std::max(bot, v);
    };
    for (int i = x - 1; i <= x + 1; i++)
      if (i >= 0 && i < w) take(ys[i]);
    if (x >= 2) take((ys[x - 2] + ys[x - 1]) / 2);
    if (x + 2 < w) take((ys[x + 1] + ys[x + 2]) / 2);
    cy0[x] = top > bot ? h : (int16_t)std::max(0, (int)floorf(top - rad));
    cy1[x] = top > bot ? -1 : (int16_t)std::min(h - 1, (int)ceilf(bot + rad));
    yMin = std::min(yMin, (int)cy0[x]);
    yMax = std::max(yMax, (int)cy1[x]);
  }
  const float rad2 = rad * rad, full2 = (rad - 1) * (rad - 1);
  for (int y = yMin; y <= yMax; y++) {
    uint8_t* row = b->data + y * b->header.stride;
    const float py = (float)y + 0.5f;
    for (int x = 0; x < w; x++) {
      if (y < cy0[x] || y > cy1[x]) continue;
      float d2 = rad2;
      for (int i = std::max(0, x - 2); i <= std::min(w - 2, x + 1); i++) {
        const SparkSeg& g = seg[i];
        if (!g.ok || py < g.lo || py > g.hi) continue;
        const float ex0 = (float)(x - i), ey0 = py - g.ay;  // pixel centre minus vertex i
        float t = (ex0 + ey0 * g.dy) * g.inv;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        const float ex = ex0 - t, ey = ey0 - t * g.dy;
        d2 = std::min(d2, ex * ex + ey * ey);
      }
      if (d2 >= rad2) continue;
      row[x] = d2 <= full2 ? 255 : (uint8_t)((rad - sqrtf(d2)) * 255);
    }
  }
}

// Repaint when the glide moved a quarter of a pixel or the axis moved; true
// when it painted. ease moves the glide and the axis on by dtMs; without it
// both jump to where they should be.
// sparkStep paints into buf without invalidating, so the draw event can use it.
bool sparkStep(Spark& s, int w, int h, uint32_t now, bool ease, uint32_t dtMs) {
  if (w < 8 || h < 8 || w > SPARK_MAX_W) return false;
  if (!s.buf || s.buf->header.w != w || s.buf->header.h != h) {
    if (s.buf) lv_draw_buf_destroy(s.buf);
    s.buf = lv_draw_buf_create(w, h, LV_COLOR_FORMAT_A8, 0);
    s.dirty = true;
    s.painted = false;
    if (!s.buf) return false;
  }
  if (!s.haveView || !ease || !isfinite(s.viewLo) || !isfinite(s.viewHi)) {
    s.viewLo = s.lo;
    s.viewHi = s.hi;
    s.haveView = true;
  } else {
    const float a = std::min(1.0f, (float)dtMs / SPARK_EASE_MS);
    s.viewLo += (s.lo - s.viewLo) * a;
    s.viewHi += (s.hi - s.viewHi) * a;
  }
  // The packet clock says one sample (plus the lag) behind the newest at
  // arrival; the glide runs at that rate and eases onto it.
  const float target = std::min(0.0f, -1.0f - SPARK_LAG + (float)(now - s.rxMs) / (float)s.gapMs);
  if (!dispSettings.smoothCharts || s.n < 3) {
    s.off = 0;
  } else if (!ease) {
    s.off = target;
  } else {
    const float run = (float)dtMs / (float)s.gapMs;
    s.off += std::max(0.0f, run + (target - s.off - run) * std::min(1.0f, (float)dtMs / SPARK_SYNC_MS));
  }
  s.off = std::min(s.off, 0.0f);
  danim(DA_SPARK, (int32_t)(s.off * 1e4f), (int32_t)(target * 1e4f), (int32_t)dtMs | (ease ? 0 : 0x40000000),
        (int32_t)(((uintptr_t)&s >> 4) & 0xffff));
  // Left edge on data, once spare samples allow: with fewer it would push
  // the glide ahead of the packet clock and the lag.
  if (s.n >= SPARK_SPAN + 3) s.off = std::max(s.off, (float)(SPARK_SPAN + 1 - s.n));
  const int32_t key = (int32_t)floorf(s.off * (float)(w - 1) / SPARK_SPAN * 4);
  const float tol = (s.hi - s.lo) / 400;
  if (!s.dirty && key == s.key && fabsf(s.viewLo - s.paintLo) <= tol && fabsf(s.viewHi - s.paintHi) <= tol)
    return false;
  sparkPaint(s, (float)(s.n - 1) + s.off);
  s.painted = true;
  s.dirty = false;
  s.key = key;
  s.paintLo = s.viewLo;
  s.paintHi = s.viewHi;
  return true;
}

bool sparkRender(TileRt& r, uint32_t now, bool ease, uint32_t dtMs) {
  if (lv_obj_has_flag(r.viz, LV_OBJ_FLAG_HIDDEN)) return false;
  if (!sparkStep(*r.spark, lv_obj_get_width(r.viz), lv_obj_get_height(r.viz), now, ease, dtMs)) return false;
  lv_obj_invalidate(r.viz);
  return true;
}

void sparkDrawEvent(lv_event_t* e) {
  Spark* s = (Spark*)lv_event_get_user_data(e);
  lv_obj_t* o = lv_event_get_target_obj(e);
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  // Charts off screen paint here, when a snapshot or a swipe draws them.
  if (s->dirty && s->drawPaint && s->buf && lv_area_get_width(&a) == (int32_t)s->buf->header.w &&
      lv_area_get_height(&a) == (int32_t)s->buf->header.h)
    sparkStep(*s, lv_area_get_width(&a), lv_area_get_height(&a), millis(), false, 0);
  if (!s->buf || !s->painted || lv_area_get_width(&a) != (int32_t)s->buf->header.w ||
      lv_area_get_height(&a) != (int32_t)s->buf->header.h)
    return;
  lv_draw_image_dsc_t d;
  lv_draw_image_dsc_init(&d);
  d.src = s->buf;
  d.recolor = lv_color_hex(s->color);
  d.recolor_opa = LV_OPA_COVER;
  lv_draw_image(lv_event_get_layer(e), &d, &a);
}

void sparkSizeEvent(lv_event_t* e) {
  const size_t idx = (size_t)(uintptr_t)lv_event_get_user_data(e);
  if (idx < s_tiles.size() && s_tiles[idx].spark) sparkRender(s_tiles[idx], millis(), false, 0);
}

// A sample for the chart: a non-finite one repeats its predecessor.
float sparkSample(const SlotHistory& hs, int i, float prev) {
  const float v = pcHistoryAt(hs, (uint8_t)i);
  return isfinite(v) ? v : prev;
}

// Take a packet's new sample (or the whole history after a gap) into the
// tile's chart and aim its axis. True when the chart changed.
bool sparkFeed(TileRt& r, const PcSource& pc, const SlotHistory& hs, int n, float scale, bool autoRate,
               uint32_t accent) {
  Spark& s = *r.spark;
  const uint8_t wasN = s.n;
  const float wasLo = s.lo, wasHi = s.hi;
  bool fed = false;
  if (!n) {
    s.n = 0;
  } else if (hs.head != s.head || hs.count != s.cnt || !s.n) {
    fed = true;
    const uint32_t dt = pc.data.sampleMs - s.rxMs;
    const float offWas = s.off;
    if (s.rxMs && dt >= 150 && dt <= 10000) s.gapMs = (s.gapMs * 3 + dt) / 4;
    s.rxMs = pc.data.sampleMs;
    const bool next = s.n && hs.count >= s.cnt && (hs.head + PC_HISTORY_LEN - s.head) % PC_HISTORY_LEN == 1;
    if (next) {
      if (s.n == SPARK_KEEP) memmove(s.v, s.v + 1, sizeof(float) * --s.n);
      s.v[s.n] = sparkSample(hs, n - 1, s.v[s.n - 1]);
      s.n++;
      s.off -= 1;  // the same place on screen, one sample further from the newest
    } else {
      for (int i = 0; i < n; i++) s.v[i] = sparkSample(hs, i, i ? s.v[i - 1] : 0.0f);
      s.n = (uint8_t)n;
      s.off = -1 - SPARK_LAG;
    }
    s.head = hs.head;
    s.cnt = hs.count;
    danim(DA_FEED, next | (int32_t)((((uintptr_t)&s >> 4) & 0xffff) << 1), (int32_t)(offWas * 1e4f),
          (int32_t)(s.off * 1e4f), (int32_t)dt);
  }
  float lo = 1e9f, hi = -1e9f;
  for (int i = std::max(0, s.n - PC_HISTORY_LEN); i < s.n; i++) {
    lo = std::min(lo, s.v[i]);
    hi = std::max(hi, s.v[i]);
  }
  if (s.n) {
    // Noise on a quiet metric must not fill the chart: span at least a tenth of the scale.
    const float minSpan = autoRate ? 0 : scale * 0.1f;
    if (hi - lo < minSpan) {
      lo = std::max(lo >= 0 ? 0.0f : lo - minSpan, (lo + hi - minSpan) / 2);
      hi = lo + minSpan;
    }
    const float pad = (hi - lo) * 0.15f + 0.5f;
    s.lo = lo - pad;
    s.hi = hi + pad;
  }
  if (!fed && s.n == wasN && s.lo == wasLo && s.hi == wasHi && s.color == accent) return false;
  s.color = accent;
  s.dirty = true;
  // The shown page glides in deckTick; other pages paint when drawn (sparkDrawEvent).
  s.drawPaint = r.page != sh.active || !sparkGliding();
  if (r.page == sh.active && s.drawPaint) lv_obj_invalidate(r.viz);
  return true;
}

// A style change refreshes the whole tile, so only on a change.
bool setOpa(lv_obj_t* o, lv_opa_t opa) {
  if (lv_obj_get_style_opa(o, LV_PART_MAIN) == opa) return false;
  lv_obj_set_style_opa(o, opa, 0);
  return true;
}

const PcSource* metricSource(const TileDef& d) {
  return d.pc == DEVICE_PC_ID ? deviceSource() : pcSource(d.pc);
}

// A reading as value and unit text.
static void metricText(const PcSource* pc, const PcMetric& m, MetricText& mt) {
  formatMetricText(m, m.value, mt);
  // The deck's uptime reads as "3d 4h".
  if (pc == deviceSource() && formatDuration(m.value, m.unit, mt.value, sizeof(mt.value))) mt.unit[0] = 0;
}

// "%" and "°" right after the number, other units after a space.
static String withUnit(const MetricText& mt) {
  if (!mt.unit[0]) return mt.value;
  return String(mt.value) + (mt.unit[0] == '%' || !strncmp(mt.unit, "\xC2\xB0", 2) ? "" : " ") + mt.unit;
}

// A battery by its name, which may be the owner's own: a word that starts with "bat".
static bool isBattery(const PcMetric& m) {
  if (m.unit[0] != '%') return false;
  for (const char* c = m.name; *c; c++)
    if ((c == m.name || !isalpha((unsigned char)c[-1])) && !strncasecmp(c, "bat", 3)) return true;
  return false;
}

// Nothing to judge: no number, or a battery at 0 %, which a running PC cannot have.
static bool noReading(const PcMetric& m) { return !isfinite(m.value) || (m.value <= 0 && isBattery(m)); }

// Where a reading sits on its bar, and whether it may warn.
struct MetricScale {
  float pct, scale;
  bool autoRate, canWarn;
  bool low;  // a battery: warns when it runs out
  int n;  // history samples
};
static MetricScale metricScale(const PcSource& pc, const PcMetric& m, uint16_t scaleMax) {
  MetricScale s;
  const SlotHistory& hs = pc.hist[m.id <= MAX_METRICS ? m.id : 0];
  s.n = hs.metricId == m.id ? hs.count : 0;
  float hi = -1e9f;
  for (int i = 0; i < s.n; i++) hi = max(hi, pcHistoryAt(hs, (uint8_t)i));
  // A rate without a set scale never warns; its bar is relative to the recent peak.
  s.autoRate = metricIsRate(m) && !scaleMax;
  // WiFi signal: the bar spans -90..-30 dBm and never warns.
  const bool dbm = !strcmp(m.unit, "dBm");
  s.scale = s.autoRate ? max(hi, m.value) : metricScaleMax(m, scaleMax);
  s.pct = !isfinite(m.value) ? 0
          : dbm               ? (m.value + 90) * 100.0f / 60
          : s.scale > 0       ? m.value * 100.0f / s.scale
                              : 0;
  s.low = isBattery(m);
  s.canWarn = !s.autoRate && !dbm && !noReading(m);
  return s;
}

constexpr float BATTERY_LOW_PCT = 20;

// Enter the warning colour at warnThresholdPct, leave it 5 points below; a battery the other way round.
static bool metricWarn(const MetricScale& s, bool was) {
  const float enter = (float)dispSettings.warnThresholdPct;
  if (s.low) return s.canWarn && enter > 0 && s.pct <= BATTERY_LOW_PCT + (was ? 5 : 0);
  return s.canWarn && enter > 0 && (was ? s.pct >= enter - 5 : s.pct >= enter);
}

static bool setBar(lv_obj_t* bar, float pct, uint32_t color) {
  bool changed = false;
  const int32_t v = (int32_t)constrain(pct, 0.0f, 100.0f);
  if (lv_bar_get_value(bar) != v) {
    lv_bar_set_value(bar, v, LV_ANIM_OFF);
    changed = true;
  }
  const lv_color_t c = lv_color_hex(color);
  if (!lv_color_eq(lv_obj_get_style_bg_color(bar, LV_PART_INDICATOR), c)) {
    lv_obj_set_style_bg_color(bar, c, LV_PART_INDICATOR);
    changed = true;
  }
  return changed;
}

String metricRowText(const TileDef& d, size_t i) {
  const PcSource* pc = metricSource(d);
  const PcMetric* m = pcMetricFind(pc, (uint8_t)d.rows[i].path.toInt());
  if (!m) return "--";
  MetricText mt;
  metricText(pc, *m, mt);
  return withUnit(mt);
}

constexpr float ICON_STEP_PCT = 5;        // a metric's icon plays a change of this share of its scale
constexpr uint32_t ICON_EVERY_MS = 10000;  // and at most this often

// What the icon's steps count: the share of the scale. A rate's scale follows its own peak,
// so there the size itself: a step is about half as much again, a few KB/s are none.
static float iconMeasure(const PcMetric& m, const MetricScale& s) {
  if (!s.autoRate) return s.pct;
  const float kb = m.unit[0] == 'K' ? 1 : m.unit[0] == 'M' ? 1024 : m.unit[0] == 'B' ? 1 / 1024.0f : 1048576;
  return 10 * log2f(1 + max(0.0f, m.value) * kb / 32);
}

// The animated icon after a packet; m null = the PC is offline. r.on holds its active state.
static void metricAnim(TileRt& r, const PcMetric* m, const MetricScale& s) {
  const TileDef& d = *r.def;
  if (!r.anim || d.iconWhen.kind == WHEN_ENTITY) return;
  const bool was = r.on, reading = m && !noReading(*m), speed = m && !strcmp(m->unit, "RPM");
  if (d.iconAlwaysOn) {
    r.on = m != nullptr;
  } else if (!reading) {
    r.on = false;
  } else if (d.iconCmp) {
    // Leaves 3 % past the limit, so a reading that sits on it does not flicker. Above 0 means more than 0.
    const float past = (m->value - d.iconAt) * d.iconCmp;
    r.on = past > (was ? -fabsf(d.iconAt) * 0.03f : 0.0f) || (past == 0 && d.iconAt != 0);
  } else {
    r.on = r.threshold || (speed && m->value > 0);
  }
  if (r.on || was || d.iconFixed()) animSetActive(r, r.on);
  // The packet that ends the active state must not start it again as a change.
  if (reading && !speed && !d.iconFixed() && (r.on || !was)) animValue(r, iconMeasure(*m, s), ICON_STEP_PCT, ICON_EVERY_MS);
}

static bool setMetricLevel(TileRt& r, uint8_t level) {
  if (level == r.threshold) return false;
  r.threshold = level;
  lv_obj_set_style_text_color(r.sub, lv_color_hex(sensorColour(r, true)), 0);
  if (r.anim) animColors(r, tileIconLook(r));
  return true;
}

// The name against the last one set: LVGL writes its dots into the label's own text.
static bool setMetricName(TileRt& r, const char* text) {
  if (r.nameText == text) return false;
  r.nameText = text;
  lv_label_set_text(r.name, text);
  if (r.chip && r.def->iconLarge) {  // its length picks the font there
    r.fitW = 0;
    fitTile(r);
  }
  return true;
}

// Rows: name, bar and value per metric (the box user data is its warn state),
// the detail metrics' values in the line under them.
static bool applyMetricRows(TileRt& r) {
  const TileDef& d = *r.def;
  const PcSource* pc = metricSource(d);
  bool changed = false, text = false, any = false;
  if (!d.label.length()) text |= setMetricName(r, pc ? pc->name : tx(L_PC_OFFLINE));
  const int n = LV_MIN((int)lv_obj_get_child_count(r.rows), (int)d.rows.size());
  for (int i = 0; i < n; i++) {
    lv_obj_t* box = lv_obj_get_child(r.rows, i);
    lv_obj_t* value = lv_obj_get_child(box, 2);
    const PcMetric* m = pcMetricFind(pc, (uint8_t)d.rows[i].path.toInt());
    any |= m != nullptr;
    text |= setText(lv_obj_get_child(box, 0), m ? m->name : "--");
    text |= metricRowText(d, i) != lv_label_get_text(value);
    const bool was = lv_obj_get_user_data(box) != nullptr;
    const MetricScale s = m ? metricScale(*pc, *m, 0) : MetricScale{};
    const bool warn = m && metricWarn(s, was);
    if (warn != was) {
      lv_obj_set_user_data(box, (void*)(uintptr_t)warn);
      // Off inherits the tile text colour, so Glass auto text reaches it.
      if (warn) lv_obj_set_style_text_color(value, lv_color_hex(C_WARN), 0);
      else lv_obj_remove_local_style_prop(value, LV_STYLE_TEXT_COLOR, 0);
      changed = true;
    }
    changed |= setBar(lv_obj_get_child(box, 1), s.pct, warn ? C_WARN : metricChart(d));
    if (!i) {  // the icon follows the first row
      changed |= setMetricLevel(r, warn);
      metricAnim(r, m, s);
    }
  }
  if (r.detail) {
    String line;
    for (uint8_t id : d.detailMetrics) {
      const PcMetric* m = pcMetricFind(pc, id);
      if (!m) continue;
      MetricText mt;
      metricText(pc, *m, mt);
      if (line.length()) line += "  \xC2\xB7  ";
      line += withUnit(mt);
    }
    changed |= setText(r.detail, line.c_str());
  }
  if (text) layoutRows(r);
  return setOpa(r.obj, any ? LV_OPA_COVER : LV_OPA_50) || changed || text;
}

// Pull the latest companion packet into one metric tile. True when it changed.
bool applyPcToTile(TileRt& r) {
  const TileDef& d = *r.def;
  if (r.rows) return applyMetricRows(r);
  const PcSource* pc = metricSource(d);
  const PcMetric* m = pcMetricFind(pc, d.metric);
  bool changed = false;
  if (!m) {
    changed |= setMetricLevel(r, 0);
    metricAnim(r, nullptr, {});
    changed |= setText(r.sub, "--");
    changed |= setText(r.unit, "");
    if (!d.label.length()) {
      char off[64];
      snprintf(off, sizeof(off), tx(L_NAME_OFFLINE), pc ? pc->name : "");
      if (!pc || !pc->data.online) changed |= setMetricName(r, pc ? off : tx(L_PC_OFFLINE));
      // Only this reading is missing: the metric's name stays, the PC's stands in when it is not known.
      else if (!r.nameText.length() || r.nameText == off || r.nameText == tx(L_PC_OFFLINE)) changed |= setMetricName(r, pc->name);
    }
    return setOpa(r.obj, LV_OPA_50) || changed;
  }
  changed |= setOpa(r.obj, LV_OPA_COVER);
  bool text = false;
  if (!d.label.length()) text |= setMetricName(r, m->name);
  MetricText mt;
  metricText(pc, *m, mt);
  text |= setText(r.sub, mt.value);
  text |= setText(r.unit, mt.unit);
  if (text) fitValue(r);
  changed |= text;

  const MetricScale s = metricScale(*pc, *m, d.scaleMax);
  const uint8_t level = d.hasWarn || d.hasCrit ? (noReading(*m) ? 0 : thresholdLevel(d, m->value, r.threshold))
                                               : metricWarn(s, r.threshold != 0);
  changed |= setMetricLevel(r, level);
  metricAnim(r, m, s);
  const uint32_t accent = level ? sensorColour(r) : metricChart(d);
  if (r.viz && d.style == METRIC_BAR) {
    changed |= setBar(r.viz, s.pct, accent);
  } else if (r.spark) {
    const SlotHistory& hs = pc->hist[d.metric <= MAX_METRICS ? d.metric : 0];
    changed |= sparkFeed(r, *pc, hs, s.n, s.scale, s.autoRate, accent);
  }
  return changed;
}

lv_obj_t* makeRows(lv_obj_t* t, const TileDef& d) {
  if ((!d.http.enabled && d.type != TILE_METRIC) || d.rows.empty()) return nullptr;
  const auto plain = [](lv_obj_t* o) {
    lv_obj_remove_flag(o, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  };
  lv_obj_t* rows = lv_obj_create(t);
  lv_obj_remove_style_all(rows);
  plain(rows);
  for (const SensorRowDef& row : d.rows) {
    lv_obj_t* box = lv_obj_create(rows);
    lv_obj_remove_style_all(box);
    plain(box);
    lv_obj_t* label = lv_label_create(box);
    lv_label_set_text(label, row.label.c_str());
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_style_text_opa(label, LV_OPA_70, 0);
    lv_obj_t* bar = lv_bar_create(box);
    plain(bar);
    lv_bar_set_range(bar, 0, 100);
    lv_obj_set_style_bg_color(bar, lv_color_hex(C_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_t* value = lv_label_create(box);
    lv_label_set_text(value, "--");
    lv_label_set_long_mode(value, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
  }
  return rows;
}

lv_obj_t* makeDetail(lv_obj_t* t, const TileDef& d) {
  if (!d.http.enabled || !d.detail.length()) return nullptr;
  lv_obj_t* l = lv_label_create(t);
  lv_label_set_text(l, "");
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_text_opa(l, LV_OPA_70, 0);
  return l;
}

// Number big at the bottom, or a chart / bar under a smaller number (wide
// tiles only; fitMetric hides the chart on small ones).
void makeMetricContent(TileRt& r, lv_obj_t* t) {
  const TileDef& d = *r.def;
  const MetricStyle style = d.style;
  const bool sensor = d.type == TILE_SENSOR;
  const uint32_t accent = sensor ? sensorLine(r) : metricAccent(d);
  if (!sensor) lv_obj_remove_flag(t, LV_OBJ_FLAG_CLICKABLE);  // read-only

  r.name = lv_label_create(t);
  lv_label_set_text(r.name, d.label.length() ? d.label.c_str() : sensor && !d.noName ? tileLabel(d).c_str() : "");
  r.nameText = lv_label_get_text(r.name);
  // On glass the accent alone is hard to read: lift it toward white.
  const lv_color_t nameCol = lv_color_hex(accent);
  lv_obj_set_style_text_color(r.name, s_theme == THEME_GLASS ? lv_color_mix(lv_color_white(), nameCol, 110) : nameCol, 0);
  lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_DOTS);
  // A chosen icon sits before the name, as a child of its label (fitMetricIcon pads the name).
  // A metric's sits in a box, which the large layout moves beside the text.
  const bool glyph = d.icon.length() && d.icon != "none";
  if (glyph || (!sensor && d.anim.length() && d.icon != "none" && tweenHas(d.anim))) {
    if (!sensor) {
      r.chip = lv_obj_create(r.name);
      lv_obj_remove_style_all(r.chip);
      lv_obj_remove_flag(r.chip, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
      lv_obj_set_style_text_color(r.chip, lv_obj_get_style_text_color(r.name, LV_PART_MAIN), 0);
    }
    r.icon = lv_label_create(r.chip ? r.chip : r.name);
    if (r.chip) lv_obj_center(r.icon);
    lv_obj_remove_flag(r.icon, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_add_flag(r.name, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    if (d.hasIconColor) lv_obj_set_style_text_color(r.icon, lv_color_hex(d.iconColor), 0);
    r.iconPx = 16;
    r.iconCp = glyph ? showIcon(r.icon, d, nullptr, false, r.iconPx, 0) : 0;
  }

  // Value and unit side by side, bottoms aligned.
  lv_obj_t* row = lv_obj_create(t);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(row, 4, 0);
  lv_obj_remove_flag(row, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  r.sub = lv_label_create(row);
  lv_label_set_text(r.sub, "--");
  r.unit = lv_label_create(row);
  lv_label_set_text(r.unit, "");
  lv_obj_set_style_text_opa(r.unit, LV_OPA_70, 0);
  if (sensor) r.detail = makeDetail(t, d);
  if (!sensor && !d.rows.empty()) {
    r.rows = makeRows(t, d);
    if (!d.detailMetrics.empty()) {
      r.detail = lv_label_create(t);
      lv_label_set_text(r.detail, "");
      lv_label_set_long_mode(r.detail, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_set_style_text_opa(r.detail, LV_OPA_70, 0);
    }
    return;
  }

  // Fonts and places come from fitMetric once the tile has its size.
  if (style == METRIC_NUMBER) return;
  if (style == METRIC_BAR) {
    r.viz = lv_bar_create(t);
    lv_obj_set_size(r.viz, lv_pct(100), 8);
    lv_obj_align(r.viz, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_bar_set_range(r.viz, 0, 100);
    lv_obj_set_style_bg_color(r.viz, lv_color_hex(C_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(r.viz, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(r.viz, lv_color_hex(metricChart(d)), LV_PART_INDICATOR);
    return;
  }
  // Chart: the number top right, the line under it. PC metrics draw their own
  // (sparkPaint) to glide between packets; makeTile hooks up its events.
  if (!sensor) {
    r.spark = (Spark*)lv_malloc_zeroed(sizeof(Spark));
    if (!r.spark) return;
    r.spark->gapMs = 1000;
    r.spark->key = -1;
    r.viz = lv_obj_create(t);
    lv_obj_remove_style_all(r.viz);
    lv_obj_set_size(r.viz, lv_pct(100), lv_pct(62));
    lv_obj_align(r.viz, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_remove_flag(r.viz, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    return;
  }
  r.viz = lv_chart_create(t);
  lv_obj_remove_style_all(r.viz);
  lv_obj_set_size(r.viz, lv_pct(100), lv_pct(62));
  lv_obj_align(r.viz, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_chart_set_type(r.viz, LV_CHART_TYPE_LINE);
  lv_chart_set_div_line_count(r.viz, 0, 0);
  const int count = d.http.enabled ? HTTP_HISTORY_POINTS : HA_HISTORY_POINTS;
  lv_chart_set_point_count(r.viz, count);
  lv_obj_set_style_line_width(r.viz, 2, LV_PART_ITEMS);
  lv_obj_set_style_width(r.viz, 0, LV_PART_INDICATOR);
  lv_obj_set_style_height(r.viz, 0, LV_PART_INDICATOR);
  lv_obj_remove_flag(r.viz, LV_OBJ_FLAG_CLICKABLE);
  r.ser = lv_chart_add_series(r.viz, lv_color_hex(sensorLine(r)), LV_CHART_AXIS_PRIMARY_Y);
  r.pts = (int32_t*)lv_malloc(sizeof(int32_t) * count);
  if (!r.pts) { lv_obj_delete(r.viz); r.viz = nullptr; r.ser = nullptr; return; }
  for (int i = 0; i < count; i++) r.pts[i] = LV_CHART_POINT_NONE;
  lv_chart_set_series_ext_y_array(r.viz, r.ser, r.pts);
}

// A PC command tile shows what its PC reports: the volume, mute (lit while
// muted), the track. A fixed "sub" wins; only the portal's default icon and
// label follow (Play / pause then shows the track as its name).
void applyPcStateToTile(TileRt& r) {
  const TileDef& d = *r.def;
  if (d.tap.kind != ACT_PC || !r.sub) return;
  if (d.pcVolume && r.sliding && lv_obj_has_state(r.obj, LV_STATE_PRESSED)) return;
  const String& cmd = d.tap.cmd;
  const PcState* st = pcStateOf(pcSource(d.tap.pc));
  const int want = d.pcVolume && st ? pcVolWanted(d.tap.pc) : -1;
  const int vol = want >= 0 ? want : st ? st->vol : -1;
  String sub;
  const char* icon = nullptr;
  bool on = false;
  if (st && cmd == "volume_mute") {
    on = st->mute == 1;
    sub = on ? String(tx(L_MUTED)) : vol >= 0 ? String(vol) + "%" : String();
    if (st->mute >= 0) icon = on ? "volume-off" : "volume-high";
  } else if (st && (cmd == "volume_up" || cmd == "volume_down")) {
    if (st->vol >= 0) sub = String(st->vol) + "%";
  } else if (st && cmd.startsWith("media_") && st->media >= 0) {
    sub = st->title;
    if (st->artist[0]) sub += sub.length() ? String(" - ") + st->artist : String(st->artist);
    if (cmd == "media_play_pause") icon = st->media == PC_MEDIA_PLAYING ? "pause" : "play";
  }
  if (want >= 0) sub = String(want) + "%";
  bool changed = false;
  if (d.pcVolume) {
    const float f = vol >= 0 ? vol / 100.0f : 0;
    if (fabsf(f - r.frac) > 0.001f) {
      setSliderFill(r, f);
      changed = true;
    }
  }
  if (cmd == "media_play_pause" && r.name && (d.label.isEmpty() || d.label == "Play / pause")) {
    String name = tileLabel(d);
    if (st && st->media >= 0 && st->title[0]) {
      name = st->title;
      sub = st->artist;
    }
    if (name != tileNameText(r)) {
      setTileName(r, name.c_str());
      changed = true;
    }
  }
  if (!d.sub.length() && sub != lv_label_get_text(r.sub)) {
    lv_label_set_text(r.sub, sub.c_str());
    changed = true;
  }
  if (on != r.on) {
    setTileOn(r, on);
    changed = true;
  }
  if (!r.anim && (cmd == "volume_mute" || cmd == "media_play_pause") &&
      (d.icon.isEmpty() || d.icon == "mdi:volume-mute" || d.icon == "mdi:play-pause")) {
    const uint32_t was = r.iconCp;
    const lv_font_t* f = iconFont(r.iconPx);
    const uint32_t cp = icon && f ? iconCodepoint(icon) : 0;
    if (cp && cp != r.iconCp) {
      char u[5];
      iconUtf8(cp, u);
      lv_obj_set_style_text_font(r.icon, f, 0);
      lv_label_set_text(r.icon, u);
      r.iconCp = cp;
    } else if (!cp) {
      r.iconCp = showIcon(r.icon, d, nullptr, false, r.iconPx, r.iconCp);  // back to the default
    }
    changed = changed || r.iconCp != was;
  }
  if (changed) markPageStale(r.page);
}

// Clock tile text; "--:--" until the time is synced.
void applyClock(TileRt& r) {
  char h[4] = "--", m[4] = "--", date[32] = "";
  const char* ap = "";
  const time_t epoch = time(nullptr);
  if (epoch >= 1609459200) {
    struct tm lt;
    localtime_r(&epoch, &lt);
    snprintf(h, sizeof(h), netSettings.use24h ? "%02d" : "%d",
             netSettings.use24h ? lt.tm_hour : (lt.tm_hour + 11) % 12 + 1);
    snprintf(m, sizeof(m), "%02d", lt.tm_min);
    if (!netSettings.use24h) ap = lt.tm_hour < 12 ? "AM" : "PM";
    langFormatDate(date, sizeof(date), lt, false);
  }
  clockSkyTick(r, date);
  if (r.cfx) {
    applyClockFx(r, h, m, ap, date);
    return;
  }
  setText(r.sub, h);
  setText(r.mins, m);
  setText(r.unit, ap);
  setText(r.name, date);
  markPageStale(r.page);
}

uint32_t s_pcSeen = 0;

static void pcApplyTile(TileRt& r) {
  if (r.def->type == TILE_MEDIA && (!r.def->entity.length() || r.def->mediaAuto)) applyMedia(r);
  if (r.def->tap.kind == ACT_PC) applyPcStateToTile(r);
  if (r.def->type == TILE_METRIC && applyPcToTile(r)) markPageStale(r.page);
}

// A companion packet or an online change of any PC: refresh its tiles. The
// shown page at once, the other pages a few tiles per pass (all in one pass
// cost a frame every second).
void pcSync(bool force) {
  static size_t rest = SIZE_MAX;  // next tile of the walk over the other pages
  static int shown = -1;          // the page done when the packet came
  // Both counters only grow, so their sum moves on a packet or a deck sample.
  const bool fresh = force || pcVersion() + deviceMetricsVersion() != s_pcSeen;
  const uint32_t t0 = micros();
  // A new packet finishes the walk of the one before.
  while (rest < s_tiles.size() && (fresh || micros() - t0 < 300)) {
    TileRt& r = s_tiles[rest++];
    if (r.page != shown) pcApplyTile(r);
  }
  if (!fresh) return;
  s_pcSeen = pcVersion() + deviceMetricsVersion();
  shown = force ? -1 : sh.active;
  rest = force ? SIZE_MAX : 0;
  for (TileRt& r : s_tiles)
    if (force || r.page == shown) pcApplyTile(r);
}

}  // namespace deckui

String deckMetricText(const PcSource* pc, const PcMetric& m) {
  MetricText mt;
  deckui::metricText(pc, m, mt);
  return deckui::withUnit(mt);
}
