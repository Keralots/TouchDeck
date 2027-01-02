// Idle photo frame: loop owns LVGL and buffers; the worker only decodes JPEGs.
// Page mode (#23): a deck page takes the picture's place and stays live (FRAME_LIVE).
#include "deck_ui_int.h"
#include <esp_random.h>

namespace deckui {
namespace {

enum FrameState : uint8_t { FRAME_OFF, FRAME_LOADING, FRAME_ENTER, FRAME_IDLE, FRAME_CHANGE, FRAME_EXIT, FRAME_LIVE };
FrameState s_state = FRAME_OFF;
bool s_pageMode = false;
String s_saverPage, s_fromPage;  // page mode: the page shown asleep, the one it came from
uint16_t *s_page = nullptr, *s_base = nullptr, *s_picture = nullptr, *s_next = nullptr;
FrameRect* s_rects = nullptr;
FrameTileRun* s_runs = nullptr;
uint16_t s_rectCount = 0;
int s_width = 0, s_height = 0;
lv_obj_t *s_root = nullptr, *s_clockBox = nullptr, *s_clockTime = nullptr, *s_clockAmPm = nullptr,
         *s_clockDate = nullptr, *s_wxImg = nullptr, *s_wxTemp = nullptr;
lv_image_dsc_t s_pictureDsc = {}, s_boxDsc = {};
lv_draw_buf_t s_clockBuf = {};
uint32_t* s_clockPixels = nullptr;
uint16_t* s_boxPixels = nullptr;  // the clock box background: picture under the scrim
constexpr int FRAME_SCRIM_A = 160;  // the scrim's alpha at the screen edge, 0 at the far side
FrameRect s_box = {};
uint8_t s_boxKeep[FRAME_CLOCK_MAX_W];  // per column, 255 = the picture as it is
uint32_t s_boxSig = UINT32_MAX;        // settings the box was laid out for
lv_draw_buf_t* s_wxIcon = nullptr;
uint32_t s_wxCheck = 0, s_wxSerial = 0;
bool s_wxShown = false;
uint32_t s_changed = 0, s_clockCheck = 0, s_retry = 0, s_epoch = 0, s_galleryCheck = 0, s_wakeWait = 0;
bool s_bench = false, s_tried = false, s_nextNow = false, s_night = false;
uint8_t s_source = 0;
String s_name, s_nextName, s_error;
WallVector<uint64_t> s_shown;
PanelStats s_lastStats = {};
const char* s_animation = "none";
const char* s_lastAnimation = "none";
bool s_lastCancelled = false;
bool s_trans = false;  // a page transition (frameTransition), not the screensaver
// A page change runs quicker than a wake.
constexpr uint32_t TRANS_TILE_MS = 250, TRANS_STEP_MS = 20, TRANS_FADE_MS = 200;

// "A page" with Dim on: the page shows at Dim's levels.
bool pageDimmed() { return !presenceSettings.frame && presenceSettings.page && presenceSettings.dimPct; }

// Nothing to show at night: the night brightness is 0, or a dimmed page's night level is.
bool darkNight() { return nightScreenOff() || (pageDimmed() && nightBrightnessActive() && !sleepNightLevel()); }

portMUX_TYPE s_loadMux = portMUX_INITIALIZER_UNLOCKED;
enum LoadState : uint8_t { LOAD_IDLE, LOAD_RUNNING, LOAD_READY };
LoadState s_loadState = LOAD_IDLE;
bool s_loadCancelled = false;
struct LoadJob {
  char path[64];
  int w, h;
  uint32_t epoch;
  uint16_t* pixels;
  bool ok;
};
LoadJob s_load = {};

LoadState loadState() {
  portENTER_CRITICAL(&s_loadMux);
  const LoadState state = s_loadState;
  portEXIT_CRITICAL(&s_loadMux);
  return state;
}

void loadJob() {
  portENTER_CRITICAL(&s_loadMux);
  LoadJob job = s_load;
  portEXIT_CRITICAL(&s_loadMux);
  job.pixels = (uint16_t*)heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_SPIRAM);
  job.ok = wallLoadPicture(job.path, job.w, job.h, job.pixels);
  portENTER_CRITICAL(&s_loadMux);
  const bool cancelled = s_loadCancelled;
  if (cancelled) {
    s_load = {};
    s_loadState = LOAD_IDLE;
  } else {
    s_load = job;
    s_loadState = LOAD_READY;
  }
  portEXIT_CRITICAL(&s_loadMux);
  if (cancelled) free(job.pixels);
}

// Protection ids are qualified: the wallpaper list (frame "as wallpaper") gives Daily names bare.
String protectRef(const String& name) {
  return !presenceSettings.frameSource && wallSource() == 1 && wallValidName(name) ? "d/" + name : name;
}

bool requestPicture() {
  if (loadState() != LOAD_IDLE || s_next) return false;
  const bool p = s_width < s_height;
  const auto files = wallSkipBad(p, wallFrameFiles(p));
  if (files.empty()) { s_error = "empty gallery"; return false; }
  size_t index = 0;
  if (dispSettings.wallOrder && files.size() > 1) {
    WallVector<size_t> choices;
    for (size_t i = 0; i < files.size(); i++)
      if (std::find(s_shown.begin(), s_shown.end(), files[i].id) == s_shown.end()) choices.push_back(i);
    if (choices.empty()) {
      s_shown.assign(1, wallId(s_name));
      for (size_t i = 0; i < files.size(); i++)
        if (files[i].name() != s_name) choices.push_back(i);
    }
    index = choices[esp_random() % choices.size()];
  } else {
    for (size_t i = 0; i < files.size(); i++)
      if (files[i].name() > s_name) { index = i; break; }
  }
  s_nextName = files[index].name();
  wallProtect(s_width < s_height, 3, protectRef(s_nextName));
  LoadJob job = {};
  strlcpy(job.path, wallGalleryPath(s_width < s_height, s_nextName).c_str(), sizeof(job.path));
  job.w = s_width;
  job.h = s_height;
  job.epoch = s_epoch;
  portENTER_CRITICAL(&s_loadMux);
  s_load = job;
  s_loadState = LOAD_RUNNING;
  s_loadCancelled = false;
  portEXIT_CRITICAL(&s_loadMux);
  if (!wallRunWorker(loadJob, wallOnSd(), "deck_frame")) {
    portENTER_CRITICAL(&s_loadMux);
    s_loadState = LOAD_IDLE;
    portEXIT_CRITICAL(&s_loadMux);
    s_error = "worker allocation failed";
    return false;
  }
  return true;
}

void cancelPicture() {
  uint16_t* pixels = nullptr;
  portENTER_CRITICAL(&s_loadMux);
  s_loadCancelled = true;
  if (s_loadState == LOAD_READY) {
    pixels = s_load.pixels;
    s_load = {};
    s_loadState = LOAD_IDLE;
  }
  portEXIT_CRITICAL(&s_loadMux);
  free(pixels);
}

void pollPicture() {
  if (loadState() != LOAD_READY) return;
  portENTER_CRITICAL(&s_loadMux);
  const LoadJob job = s_load;
  s_load = {};
  s_loadState = LOAD_IDLE;
  portEXIT_CRITICAL(&s_loadMux);
  if (job.epoch == s_epoch && s_state != FRAME_OFF && job.ok) {
    s_next = job.pixels;
    s_error = "";
  } else {
    free(job.pixels);
    if (job.epoch == s_epoch && !job.ok) {
      s_error = "picture decode failed";
      // Without its buffer it was short of memory: later. Else the next one at once.
      if (!job.pixels || !wallMarkBad(job.w < job.h, s_nextName)) s_retry = millis();
    }
  }
}

Src source(const uint16_t* pixels) { return {pixels, (uint16_t)s_width, true, (uint16_t)s_height}; }

// The clock box layout: fonts and rows from the settings, sizes worked out by layoutBox.
struct BoxLayout {
  bool large, right, weather;
  const lv_font_t *time, *small;
  int pad, timeY, dateY, wxY, icon;
};
BoxLayout s_lay = {};

int wxIconSize() { return presenceSettings.frameLarge ? 28 : 20; }

// Labels placed from the side the box hugs (right corners: right-aligned).
void placeBox() {
  const BoxLayout& L = s_lay;
  auto at = [&](lv_obj_t* o, int w, int x, int y) { lv_obj_set_pos(o, L.right ? s_box.w - L.pad - w + x : L.pad + x, y); };
  const int tw = textW(lv_label_get_text(s_clockTime), L.time);
  const bool ampm = !lv_obj_has_flag(s_clockAmPm, LV_OBJ_FLAG_HIDDEN);
  const int aw = ampm ? 6 + textW(lv_label_get_text(s_clockAmPm), L.small) : 0;
  at(s_clockTime, tw + aw, 0, L.timeY);
  // AM/PM on the digits' baseline.
  at(s_clockAmPm, tw + aw, tw + 6,
     L.timeY + (lineH(L.time) - L.time->base_line) - (lineH(L.small) - L.small->base_line));
  at(s_clockDate, textW(lv_label_get_text(s_clockDate), L.small), 0, L.dateY);
  if (!L.weather) return;
  const int sw = L.icon + 6 + textW(lv_label_get_text(s_wxTemp), L.small);
  const int row = std::max(L.icon, lineH(L.small));
  at(s_wxImg, sw, 0, L.wxY + (row - L.icon) / 2);
  at(s_wxTemp, sw, L.icon + 6, L.wxY + (row - lineH(L.small)) / 2);
}

// The box background baked from the picture: an LVGL gradient over RGB565 shows bands.
void bakeClockBox() {
  if (!s_clockBox || !s_picture || !s_boxPixels) return;
  for (int y = 0; y < s_box.h; y++) {
    const int sy = s_box.y + y;
    const uint16_t* src = s_picture + sy * s_width + s_box.x;
    uint16_t* dst = s_boxPixels + y * s_box.w;
    for (int x = 0; x < s_box.w; x++) dst[x] = frameClockPixel(src[x], s_boxKeep[x], 0, 0, s_box.x + x, sy);
  }
  lv_image_cache_drop(&s_boxDsc);
  s_boxDsc = {};
  s_boxDsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  s_boxDsc.header.cf = LV_COLOR_FORMAT_RGB565;
  s_boxDsc.header.w = s_box.w;
  s_boxDsc.header.h = s_box.h;
  s_boxDsc.header.stride = s_box.w * 2;
  s_boxDsc.data_size = s_box.w * s_box.h * 2;
  s_boxDsc.data = (const uint8_t*)s_boxPixels;
  lv_obj_set_style_bg_image_src(s_clockBox, &s_boxDsc, 0);
  lv_obj_invalidate(s_clockBox);
}

// Box size, place and scrim from the settings; rebakes when any of them changed.
void layoutBox(bool weather) {
  const bool large = presenceSettings.frameLarge, ampm = large && !netSettings.use24h;
  const uint8_t corner = presenceSettings.frameCorner & 3;
  const uint32_t sig = corner | large << 2 | weather << 3 | ampm << 4;
  if (sig == s_boxSig) return;
  s_boxSig = sig;
  BoxLayout& L = s_lay;
  L = {large, (corner & 1) != 0, weather, large ? &deck_font_clock_56 : &deck_font_20,
       large ? &deck_font_20 : &deck_font_14, large ? 14 : 10, large ? 12 : 6, 0, 0, wxIconSize()};
  L.dateY = L.timeY + lineH(L.time) + (large ? 8 : 6);
  int h = L.dateY + lineH(L.small);
  if (weather) {
    L.wxY = h + (large ? 6 : 4);
    h = L.wxY + std::max(L.icon, lineH(L.small));
  }
  h += large ? 12 : 7;
  const int w = std::min({large ? 320 : 220, s_width - 24, FRAME_CLOCK_MAX_W});
  s_box = {(int16_t)((corner & 1) ? s_width - 12 - w : 12), (int16_t)((corner & 2) ? 14 : s_height - 14 - h),
           (int16_t)w, (int16_t)h};
  for (int x = 0; x < w; x++) {
    const int from = L.right ? x : w - 1 - x;  // dark at the screen edge
    s_boxKeep[x] = (uint8_t)(255 - FRAME_SCRIM_A * from / (w - 1));
  }
  setFont(s_clockTime, L.time);
  setFont(s_clockAmPm, L.small);
  setFont(s_clockDate, L.small);
  setFont(s_wxTemp, L.small);
  showObj(s_clockAmPm, ampm);
  showObj(s_wxImg, weather);
  showObj(s_wxTemp, weather);
  lv_obj_set_pos(s_clockBox, s_box.x, s_box.y);
  lv_obj_set_size(s_clockBox, s_box.w, s_box.h);
  lv_image_cache_drop(&s_boxDsc);
  free(s_boxPixels);
  s_boxPixels = (uint16_t*)heap_caps_malloc(s_box.w * s_box.h * 2, MALLOC_CAP_SPIRAM);
  bakeClockBox();
}

// Weather row: true while it has something to show.
bool updateWeather() {
  if (!presenceSettings.frameWeather) return false;
  const uint32_t serial = weatherSerial();
  const int size = wxIconSize();
  const bool resized = s_wxIcon && (int)s_wxIcon->header.w != size;
  if (!resized && s_wxCheck && serial == s_wxSerial && millis() - s_wxCheck < 60000) return s_wxShown;
  s_wxCheck = millis() | 1;
  s_wxSerial = serial;
  if (resized) {
    lv_image_set_src(s_wxImg, nullptr);
    lv_draw_buf_destroy(s_wxIcon);
    s_wxIcon = nullptr;
  }
  if (!s_wxIcon) s_wxIcon = lv_draw_buf_create(size, size, LV_COLOR_FORMAT_ARGB8888, LV_STRIDE_AUTO);
  char temp[16];
  s_wxShown = s_wxIcon && wxNowIcon(s_wxIcon, temp, sizeof(temp));
  if (s_wxShown) {
    lv_image_cache_drop(s_wxIcon);
    lv_image_set_src(s_wxImg, s_wxIcon);
    lv_obj_invalidate(s_wxImg);
    setText(s_wxTemp, temp);
  }
  return s_wxShown;
}

void updateClock(bool force) {
  if (!s_clockBox) return;
  showObj(s_clockBox, presenceSettings.frameClock && !s_pageMode);
  if (!force && millis() - s_clockCheck < 1000) return;
  s_clockCheck = millis();
  const bool large = presenceSettings.frameLarge;
  const time_t epoch = time(nullptr);
  // The large digits font has no letters or dash: AM/PM is a label of its own.
  char clock[16], ampm[4] = "", date[32] = "";
  strlcpy(clock, large ? ":" : "--:--", sizeof(clock));
  if (epoch >= 1609459200) {
    struct tm lt;
    localtime_r(&epoch, &lt);
    if (netSettings.use24h) snprintf(clock, sizeof(clock), "%02d:%02d", lt.tm_hour, lt.tm_min);
    else {
      strlcpy(ampm, lt.tm_hour < 12 ? "AM" : "PM", sizeof(ampm));
      snprintf(clock, sizeof(clock), large ? "%d:%02d" : "%d:%02d %s", (lt.tm_hour + 11) % 12 + 1, lt.tm_min, ampm);
    }
    langFormatDate(date, sizeof(date), lt, false);
  }
  setText(s_clockTime, clock);
  setText(s_clockAmPm, ampm);
  setText(s_clockDate, date);
  layoutBox(updateWeather());
  placeBox();
}

void installPicture() {
  lv_image_cache_drop(&s_pictureDsc);
  s_pictureDsc = {};
  s_pictureDsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  s_pictureDsc.header.cf = LV_COLOR_FORMAT_RGB565;
  s_pictureDsc.header.w = s_width;
  s_pictureDsc.header.h = s_height;
  s_pictureDsc.header.stride = s_width * 2;
  s_pictureDsc.data_size = FRAME_BYTES;
  s_pictureDsc.data = (const uint8_t*)s_picture;
  lv_obj_set_style_bg_image_src(s_root, &s_pictureDsc, 0);
  lv_obj_invalidate(s_root);
  bakeClockBox();
}

void makeScreen() {
  s_root = lv_obj_create(lv_screen_active());
  lv_obj_remove_style_all(s_root);
  lv_obj_set_size(s_root, s_width, s_height);
  lv_obj_remove_flag(s_root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_opa(s_root, LV_OPA_COVER, 0);
  installPicture();
  s_clockBox = lv_obj_create(s_root);
  lv_obj_remove_style_all(s_clockBox);
  lv_obj_remove_flag(s_clockBox, LV_OBJ_FLAG_SCROLLABLE);
  for (lv_obj_t** l : {&s_clockTime, &s_clockAmPm, &s_clockDate, &s_wxTemp}) {
    *l = lv_label_create(s_clockBox);
    lv_label_set_text(*l, "");
    lv_obj_set_style_text_color(*l, lv_color_white(), 0);
  }
  s_wxImg = lv_image_create(s_clockBox);
  s_boxSig = UINT32_MAX;
  s_wxCheck = 0;
  updateClock(true);
}

bool capturePage() {
  s_page = (uint16_t*)heap_caps_aligned_alloc(64, FRAME_BYTES, MALLOC_CAP_SPIRAM);
  s_base = (uint16_t*)heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_SPIRAM);
  Page& page = s_pages[sh.active];
  const int capacity = lv_obj_get_child_count(page.grid) + 1;
  s_rects = (FrameRect*)heap_caps_malloc(capacity * sizeof(FrameRect), MALLOC_CAP_SPIRAM);
  s_runs = (FrameTileRun*)heap_caps_malloc(capacity * sizeof(FrameTileRun), MALLOC_CAP_SPIRAM);
  if (!s_page || !s_base || !s_rects || !s_runs) return false;
  lv_obj_update_layout(page.root);
  lv_draw_buf_t buf;
  if (lv_draw_buf_init(&buf, s_width, s_height, LV_COLOR_FORMAT_RGB565, s_width * 2,
                       s_page, FRAME_BYTES) != LV_RESULT_OK ||
      lv_snapshot_take_to_draw_buf(page.root, LV_COLOR_FORMAT_RGB565, &buf) != LV_RESULT_OK) return false;
  const lv_image_dsc_t* sharp = s_theme == THEME_GLASS ? wallSharp() : nullptr;
  const uint16_t color = lv_color_to_u16(lv_color_hex(C_BG));
  for (int y = 0; y < s_height; y++) {
    uint16_t* row = s_base + y * s_width;
    if (sharp) memcpy(row, sharp->data + y * sharp->header.stride, s_width * 2);
    else std::fill(row, row + s_width, color);
  }
  s_rectCount = 0;
  if (s_header) s_rects[s_rectCount++] = {0, 0, (int16_t)s_width, HEADER_H};
  for (uint32_t i = 0; i < lv_obj_get_child_count(page.grid); i++) {
    lv_obj_t* tile = lv_obj_get_child(page.grid, i);
    if (lv_obj_has_flag(tile, LV_OBJ_FLAG_HIDDEN)) continue;
    const TileRt* r = tileOf(tile);
    if (r && r->frameObj) continue;  // leaves with its frame
    lv_area_t a;
    lv_obj_get_coords(tile, &a);
    const int x = std::max<int>(0, a.x1), y = std::max<int>(0, a.y1);
    const int x2 = std::min<int>(s_width - 1, a.x2), y2 = std::min<int>(s_height - 1, a.y2);
    if (x2 >= x && y2 >= y) s_rects[s_rectCount++] = {(int16_t)x, (int16_t)y, (int16_t)(x2 - x + 1), (int16_t)(y2 - y + 1)};
  }
  std::sort(s_rects, s_rects + s_rectCount, [](const FrameRect& a, const FrameRect& b) {
    return a.y == b.y ? a.x < b.x : a.y < b.y;
  });
  return true;
}

void finish(bool back);

bool snapActive(uint16_t*& out) {
  out = (uint16_t*)heap_caps_aligned_alloc(64, FRAME_BYTES, MALLOC_CAP_SPIRAM);
  if (!out) return false;
  Page& page = s_pages[sh.active];
  lv_obj_update_layout(page.root);
  lv_draw_buf_t buf;
  return lv_draw_buf_init(&buf, s_width, s_height, LV_COLOR_FORMAT_RGB565, s_width * 2, out, FRAME_BYTES) ==
             LV_RESULT_OK &&
         lv_snapshot_take_to_draw_buf(page.root, LV_COLOR_FORMAT_RGB565, &buf) == LV_RESULT_OK;
}

void startAnimation(FrameState state) {
  panelQuiesce();
  updateClock(true);
  free(s_clockPixels);
  s_clockPixels = presenceSettings.frameClock && !s_pageMode ?
      (uint32_t*)heap_caps_aligned_alloc(64, s_box.w * s_box.h * 4, MALLOC_CAP_SPIRAM) : nullptr;
  // The text only: the compositor draws the scrim over the moving picture.
  lv_obj_set_style_bg_image_opa(s_clockBox, LV_OPA_TRANSP, 0);
  if (s_clockPixels &&
      (lv_draw_buf_init(&s_clockBuf, s_box.w, s_box.h, LV_COLOR_FORMAT_ARGB8888, s_box.w * 4,
                        s_clockPixels, s_box.w * s_box.h * 4) != LV_RESULT_OK ||
       lv_snapshot_take_to_draw_buf(s_clockBox, LV_COLOR_FORMAT_ARGB8888, &s_clockBuf) != LV_RESULT_OK)) {
    free(s_clockPixels);
    s_clockPixels = nullptr;
  }
  lv_obj_set_style_bg_image_opa(s_clockBox, LV_OPA_COVER, 0);
  FrameScene scene = {};
  scene.base = source(state == FRAME_CHANGE ? s_picture : s_base);
  scene.picture = source(state == FRAME_CHANGE ? s_next : s_picture);
  scene.page = source(s_page);
  scene.waking = state == FRAME_EXIT;
  scene.clockFade = state != FRAME_CHANGE;
  scene.rects = s_rects;
  scene.runs = s_runs;
  scene.count = state == FRAME_CHANGE ? 0 : s_rectCount;
  if (s_trans) {
    scene.tileMs = TRANS_TILE_MS;
    scene.stepMs = TRANS_STEP_MS;
  }
  if (s_clockPixels) {
    scene.clock = s_clockPixels;
    scene.clockStride = s_clockBuf.header.stride / 4;
    scene.clockRect = s_box;
    scene.clockKeep = s_boxKeep;
  }
  const uint32_t duration = s_trans ? frameTilesMs(s_rectCount, TRANS_TILE_MS, TRANS_STEP_MS) + TRANS_FADE_MS :
                            state == FRAME_CHANGE ? 1000 : presenceSettings.frameAnim ?
                            frameTilesMs(s_rectCount) + FRAME_FADE_MS : 0;
  compBeginFrame(scene, duration);
  s_state = state;
  s_animation = s_trans ? "page" : state == FRAME_ENTER ? "enter" : state == FRAME_EXIT ? "exit" : "next";
}

void recordAnimation(const PanelStats& stats, bool cancelled) {
  s_lastStats = stats;
  s_lastAnimation = s_animation;
  s_lastCancelled = cancelled;
  Serial.printf("Deck frame: %s%s frames=%u avg=%uus max=%uus gap=%uus\n", s_lastAnimation,
                cancelled ? " cancelled" : "", (unsigned)stats.frames, (unsigned)stats.frameUsAvg,
                (unsigned)stats.frameUsMax, (unsigned)stats.gapMaxUs);
}

void shown() {
  s_name = s_nextName;
  wallProtect(s_width < s_height, 2, protectRef(s_name));
  wallProtect(s_width < s_height, 3, "");
  if (std::find(s_shown.begin(), s_shown.end(), wallId(s_name)) == s_shown.end())
    s_shown.push_back(wallId(s_name));
  s_changed = millis();
  s_nextNow = false;
}

// The deck may have changed while asleep: catch it up, then take the page image again.
void wake() {
  // A wallpaper made under the picture leaves no room for the page image: let it finish.
  if (wallBusy() && (!s_wakeWait || millis() - s_wakeWait < 5000)) {
    if (!s_wakeWait) s_wakeWait = millis() | 1;
    return;
  }
  s_wakeWait = 0;
  if (s_pageMode) {
    stopGestures();
    freePageImages();
    if (!snapActive(s_picture)) {
      frameAbort();
      return;
    }
    makeScreen();
    const String& want = presenceSettings.wakePage;
    frameJumpTo(want.length() && pageIndexOf(want) >= 0 ? want : s_fromPage);
    if (activePageId() == s_saverPage) {  // it stays: nothing comes in
      finish(false);
      return;
    }
    lv_obj_move_foreground(s_root);
    if (!s_count || !capturePage()) {
      frameAbort();
      return;
    }
    startAnimation(FRAME_EXIT);
    return;
  }
  frameCatchUp(presenceSettings.wakePage);
  if (!frameActive()) return;
  wallpaperWake();
  lv_obj_move_foreground(s_root);  // a rebuild adds pages above it
  free(s_page); free(s_base); free(s_rects); free(s_runs);
  s_page = s_base = nullptr;
  s_rects = nullptr;
  s_runs = nullptr;
  if (!s_count || !capturePage()) {
    frameAbort();
    return;
  }
  startAnimation(FRAME_EXIT);
}

bool enter() {
  if (s_state != FRAME_OFF || !s_disp || !s_count || getScreenState() != SCREEN_DECK ||
      s_qp.open || s_modalCard || s_ed.root || sh.owned || compMode() != COMP_NONE ||
      touchIsDown() || manualDisplayOff() || darkNight()) return false;
  const bool pageMode = !presenceSettings.frame && presenceSettings.page;
  if (pageMode && pageIndexOf(presenceSettings.pageId) < 0 && !frameOpenPage(presenceSettings.pageId)) {
    s_tried = true;  // a hidden page: the screen goes off, as with an empty gallery
    s_error = "page not shown";
    return false;
  }
  s_pageMode = pageMode;
  s_saverPage = presenceSettings.pageId;
  s_fromPage = activePageId();
  printerFreeHidden();
  // No card is open: its two kept screen buffers make room for ours.
  cardUnderFree();
  fxCardPicFree();
  stopGestures();
  freePageImages();
  s_width = logicalW();
  s_height = logicalH();
  s_source = wallFrameSource();
  s_galleryCheck = millis();
  s_error = "";
  s_name = "";
  s_shown.clear();
  ++s_epoch;
  s_state = FRAME_LOADING;
  s_retry = 0;
  s_tried = true;
  s_wakeWait = 0;
  portENTER_CRITICAL(&s_mux);
  sh.swipeEnabled = false;
  portEXIT_CRITICAL(&s_mux);
  if (pageDimmed()) setIdleSleep(true, sleepDimLevel(), sleepNightLevel());
  else setIdleSleep(true, 255);
  if (!s_pageMode && loadState() == LOAD_IDLE && !requestPicture()) {
    frameAbort();
    setIdleSleep(true, 0);
    return false;
  }
  return true;
}

// The overlay and every buffer; the state is the caller's.
void release() {
  cancelPicture();  // A running decoder frees its own output when it finishes.
  if (s_root) {
    lv_obj_delete(s_root);
    wallRestartTimer();  // else an overdue Glass change follows the wake
  }
  s_root = s_clockBox = s_clockTime = s_clockAmPm = s_clockDate = s_wxImg = s_wxTemp = nullptr;
  if (s_wxIcon) lv_draw_buf_destroy(s_wxIcon);
  s_wxIcon = nullptr;
  lv_image_cache_drop(&s_pictureDsc);
  lv_image_cache_drop(&s_boxDsc);
  free(s_clockPixels);
  s_clockPixels = nullptr;
  free(s_boxPixels);
  s_boxPixels = nullptr;
  free(s_page); free(s_base); free(s_picture); free(s_next); free(s_rects); free(s_runs);
  s_page = s_base = s_picture = s_next = nullptr;
  s_rects = nullptr;
  s_runs = nullptr;
  s_rectCount = 0;
  for (int i = 0; i < s_count; i++) s_pages[i].stale = true;
  lv_obj_invalidate(lv_screen_active());
  ++s_gen;
}

// Page mode: the shown page's tiles leave over the saver page's picture.
void pageEnter() {
  if (activePageId() == s_saverPage) {  // already there: nothing to animate
    s_state = FRAME_LIVE;
    return;
  }
  if (!capturePage()) {
    s_error = "snapshot allocation failed";
    frameAbort();
    setIdleSleep(true, 0);
    return;
  }
  frameJumpTo(s_saverPage);
  if (activePageId() != s_saverPage || !snapActive(s_picture)) {
    s_error = "page not shown";
    frameAbort();
    setIdleSleep(true, 0);
    return;
  }
  makeScreen();
  startAnimation(FRAME_ENTER);
}

// back: page mode cut short goes back to the page it came from.
void finish(bool back) {
  if (s_state == FRAME_OFF) return;
  panelQuiesce();
  PanelStats stats;
  if (compFrameResult(stats)) recordAnimation(stats, true);
  ++s_epoch;
  wallProtect(s_width < s_height, 2, "");
  wallProtect(s_width < s_height, 3, "");
  release();
  s_state = FRAME_OFF;
  s_bench = s_nextNow = false;
  // A page transition is not the saver: s_fromPage is left over from the last sleep.
  if (back && s_pageMode && !s_trans && s_fromPage.length() && activePageId() == s_saverPage) frameJumpTo(s_fromPage);
  s_pageMode = s_trans = false;
}

// Something else took the screen (a card, another page): awake where it is.
void liveEnd() {
  s_state = FRAME_OFF;
  s_pageMode = s_bench = false;
  presenceWake();
}

}  // namespace

// Page change with the wake animation: the old page is the picture the new page's tiles fly in over.
bool frameTransition(const String& to) {
  if (s_state != FRAME_OFF || !s_disp || !s_count || getScreenState() != SCREEN_DECK || s_qp.open ||
      s_modalCard || s_ed.root || sh.owned || compMode() != COMP_NONE) return false;
  const int idx = pageIndexOf(to);
  if (idx < 0 || idx == sh.active) return false;
  stopGestures();
  freePageImages();
  s_width = logicalW();
  s_height = logicalH();
  s_pageMode = s_trans = true;  // page mode: no clock
  s_state = FRAME_EXIT;
  if (!snapActive(s_picture)) {
    finish(false);
    return false;
  }
  makeScreen();
  frameJumpTo(to);
  lv_obj_move_foreground(s_root);
  if (!capturePage()) {
    finish(false);
    return false;
  }
  startAnimation(FRAME_EXIT);
  return true;
}

bool frameActive() { return s_state != FRAME_OFF && s_state != FRAME_LIVE; }
bool frameIdle() { return s_state == FRAME_IDLE; }
bool frameLive() { return s_state == FRAME_LIVE; }

void frameAbort() { finish(true); }

bool frameSleep(bool sleep) {
  const bool night = darkNight();
  if (!sleep || night != s_night) s_tried = false;
  s_night = night;
  if (s_state != FRAME_OFF) {
    if (!sleep && !s_bench) setIdleSleep(false, 0);
    return true;
  }
  if ((!presenceSettings.frame && !presenceSettings.page) || !sleep) return false;
  if (!s_tried) enter();
  if (s_state == FRAME_OFF) setIdleSleep(true, 0);
  return true;
}

void frameTick() {
  pollPicture();
  if (s_state == FRAME_OFF) return;
  const bool live = s_state == FRAME_LIVE, trans = s_trans;
  // A page transition runs awake: the night (a 0% night screen peeks) and sleep are the saver's.
  // A live page already woken goes through wake() below, also at night.
  const bool dark = !trans && darkNight() && !(live && !idleSleepActive());
  if (getScreenState() != SCREEN_DECK || manualDisplayOff() || dark ||
      (!s_pageMode && s_source != wallFrameSource()) || s_width != logicalW() || s_height != logicalH() ||
      (!live && (s_qp.open || s_modalCard || s_ed.root))) {
    frameAbort();
    if (!trans) setIdleSleep(getScreenState() == SCREEN_DECK, 0);
    if (dark) s_tried = false;  // retry when it ends, also when that falls between two presence polls
    return;
  }
  if (live) {
    if (activePageId() != s_saverPage || s_qp.open || s_modalCard || s_ed.root) liveEnd();
    else if (!idleSleepActive()) wake();
    return;
  }
  if (s_state == FRAME_LOADING) {
    if (!idleSleepActive()) { frameAbort(); return; }
    if (s_pageMode) {
      pageEnter();
      return;
    }
    if (!s_next) {
      if (loadState() == LOAD_IDLE && (s_retry || !requestPicture())) {
        frameAbort();
        setIdleSleep(true, 0);
      }
      return;
    }
    if (!capturePage()) {
      s_error = "snapshot allocation failed";
      frameAbort();
      setIdleSleep(true, 0);
      return;
    }
    s_picture = s_next;
    s_next = nullptr;
    shown();
    makeScreen();
    startAnimation(FRAME_ENTER);
  }
  if (s_state == FRAME_ENTER || s_state == FRAME_EXIT || s_state == FRAME_CHANGE) {
    PanelStats stats;
    if (!compFrameResult(stats)) return;
    recordAnimation(stats, false);
    panelQuiesce();
    if (s_state == FRAME_EXIT) { finish(false); return; }
    if (s_pageMode) {  // entered: the page itself from now on
      release();
      s_state = FRAME_LIVE;
      return;
    }
    if (s_state == FRAME_CHANGE) {
      lv_image_cache_drop(&s_pictureDsc);
      free(s_picture);
      s_picture = s_next;
      s_next = nullptr;
      installPicture();
      shown();
    }
    // Only the enter and exit animations use the page image; wake takes a new one.
    free(s_page); free(s_base); free(s_rects); free(s_runs);
    s_page = s_base = nullptr;
    s_rects = nullptr;
    s_runs = nullptr;
    s_state = FRAME_IDLE;
  }
  if (s_state != FRAME_IDLE) return;
  if (!idleSleepActive()) { wake(); return; }
  updateClock(false);
  const uint32_t now = millis();
  if (now - s_galleryCheck >= 5000) {
    s_galleryCheck = now;
    if (wallFrameFiles(s_width < s_height).empty()) {
      s_error = "empty gallery";
      frameAbort();
      setIdleSleep(true, 0);
      return;
    }
  }
  if (!s_next && loadState() == LOAD_IDLE && (!s_retry || now - s_retry >= 30000)) {
    if (!requestPicture()) {
      s_retry = now;
      if (s_error == "empty gallery") {
        frameAbort();
        setIdleSleep(true, 0);
        return;
      }
    }
  }
  if (s_next && (s_nextNow || now - s_changed >= presenceSettings.frameEvery * 60000UL)) {
    if (!wallExists(s_width < s_height, s_nextName)) {
      free(s_next);
      s_next = nullptr;
      return;
    }
    startAnimation(FRAME_CHANGE);
  }
}

}  // namespace deckui

bool deckFrameCommand(const String& op) {
  using namespace deckui;
  if (op == "enter") {
    if (!enter()) return false;
    s_bench = true;
    return true;
  }
  if (op == "exit") {
    if (s_state == FRAME_OFF) return false;
    s_bench = false;
    presenceWake();
    return true;
  }
  if (op == "next" && (s_state == FRAME_IDLE || s_state == FRAME_ENTER)) {
    s_nextNow = true;
    return true;
  }
  return false;
}

void deckFrameJson(JsonObject out) {
  using namespace deckui;
  const char* names[] = {"off", "loading", "entering", "idle", "changing", "exiting", "live"};
  out["state"] = names[s_state];
  out["mode"] = s_pageMode ? "page" : "photo";
  out["picture"] = s_name;
  out["nextReady"] = s_next != nullptr;
  out["loading"] = loadState() == LOAD_RUNNING;
  out["error"] = s_error;
  out["animation"] = s_lastAnimation;
  out["cancelled"] = s_lastCancelled;
  out["frames"] = s_lastStats.frames;
  out["averageUs"] = s_lastStats.frameUsAvg;
  out["maxUs"] = s_lastStats.frameUsMax;
  out["longestGapUs"] = s_lastStats.gapMaxUs;
  out["buildAverageUs"] = s_lastStats.buildUsAvg;
  out["flushAverageUs"] = s_lastStats.flushUsAvg;
}
