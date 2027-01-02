// Guition JC3248W535 deck UI. See deck_ui.h for the threading contract.
#include "deck_ui_int.h"
#include "deck_daily.h"
#include <src/misc/lv_anim_private.h>  // lv_anim_enable_vsync_mode
#include <src/core/lv_refr_private.h>     // snapBand
#include <src/display/lv_display_private.h>
#include <src/draw/lv_draw_private.h>
#include "deck_mqtt.h"
#include "psram_json.h"
#include "deck_viz.h"

namespace deckui {

// Page images are refreshed one per pass, at most this often (each costs
// ~40 ms of loop time at 480x320).
constexpr uint32_t SNAP_SPACING_MS = 40;
constexpr uint32_t NEAR_SNAP_MAX_MS = 30000;  // a neighbour image older than this is refreshed at once
constexpr uint32_t SNAP_RETRY_MS = 1000;  // a page whose image buffer could not be allocated
constexpr uint32_t PANEL_SNAP_MS = 5000;  // a stale panel image waits at most this long behind busy pages
constexpr uint32_t STATS_MS = 10000;
constexpr uint32_t SLIDE_MS = 280;

struct GlassCacheEntry {
  String id;
  std::vector<uint32_t> key;
  lv_draw_buf_t* buffer = nullptr;
};
GlassCacheEntry s_glassCache[MAX_PAGES];
bool s_frameSync = false;  // frameCatchUp: rebuilds and page changes keep the frame

void clearGlassCache() {
  for (GlassCacheEntry& c : s_glassCache) {
    if (c.buffer) lv_draw_buf_destroy(c.buffer);
    c = {};
  }
}

// Theme colours (D11): Midnight (mockup A, default), Daylight, or Glass
// (Midnight text, tiles of tinted glass over a wallpaper), set by
// setPalette() before the pages are built.
uint8_t s_theme = 0;
uint32_t C_BG, C_TILE, C_TILE_PRESSED, C_TILE_LINE, C_CHIP, C_TEXT, C_TEXT_ON, C_TITLE,
    C_CLOCK, C_OK, C_DIM, C_PANEL, C_TRACK, C_BUTTON;

void setPalette(uint8_t theme) {
  clearGlassCache();
  s_theme = theme <= THEME_GLASS ? theme : THEME_MIDNIGHT;
  const bool day = s_theme == THEME_DAYLIGHT, glass = s_theme == THEME_GLASS;
  C_BG = day ? 0xECEFF3 : 0x0D0F13;
  C_TILE = day ? 0xFFFFFF : glass ? 0x0B0E13 : 0x1A1D23;  // glass: the tint
  C_TILE_PRESSED = day ? 0xDFE3E9 : glass ? 0x000000 : 0x2A2F38;
  C_TILE_LINE = day ? 0xD9DDE4 : glass ? 0xFFFFFF : 0x1A1D23;
  C_CHIP = day ? 0xE9ECF1 : 0x272B33;
  C_TEXT = day ? 0x1D2129 : 0xE6E8EC;
  C_TEXT_ON = 0x221602;
  C_TITLE = day ? 0x161A20 : 0xF1F2F4;
  C_CLOCK = day ? 0x4A5160 : 0xC9CDD6;
  C_OK = day ? 0x23966F : 0x5CC9A7;
  C_DIM = day ? 0x8D95A3 : 0x596070;
  C_PANEL = day ? 0xF8F9FB : 0x161A20;
  C_TRACK = day ? 0xD9DEE5 : 0x2E333C;
  C_BUTTON = day ? 0xDFE3E9 : 0x272B33;
}

// An icon in its round chip: on Daylight a light tint of the accent behind a
// darker accent, since pale accents (amber, yellow) vanish on white.
// An icon in this accent on its chip: darker on Daylight's light chips.
lv_color_t iconInk(uint32_t accent) {
  const lv_color_t a = lv_color_hex(accent);
  return s_theme == THEME_DAYLIGHT ? lv_color_mix(a, lv_color_black(), 165) : a;
}

void styleIconChip(lv_obj_t* chip, uint32_t accent) {
  const lv_color_t a = lv_color_hex(accent);
  const bool day = s_theme == THEME_DAYLIGHT;
  lv_obj_set_style_bg_color(chip, day ? lv_color_mix(a, lv_color_white(), 60) : lv_color_hex(C_CHIP), 0);
  lv_obj_set_style_text_color(chip, iconInk(accent), 0);
}

lv_display_t* s_disp = nullptr;
lv_indev_t* s_indev = nullptr;
DeckConfig s_cfg;
Page s_pages[MAX_PAGES];
std::vector<TileRt> s_tiles;
int s_count = 0;
int s_built = 0;  // s_pages in use: the shown pages, then the parked "when" pages
uint32_t s_gen = 1;
uint32_t s_lastSnapMs = 0;
uint32_t s_panelSnapMs = 0;
uint32_t s_lastClockCheck = 0;
int s_lastMinute = -1;
int s_lastWifi = -1;
uint32_t s_lastStats = 0;
uint32_t s_waitTimeouts = 0;
uint32_t s_snapUsMax = 0;
uint32_t s_passT0 = 0;
lv_style_transition_dsc_t s_pressTrans;

// Shared with the touch task, guarded by s_mux. `active` is only written by
// the loop task.
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

Shared sh;
int s_zonesPage = -1;     // page the zones were taken from
bool s_zonesDirty = true;  // tiles rebuilt or moved: take them again
static bool s_prnPagesUp = false;  // a printer page is built
static bool s_prnFree = false;      // a printer page is built but its printer is off (printerFreeHidden)
static uint32_t s_prnBuildAt = 0;   // a powered printer's page is built from then (printerPages)
static bool s_wallRoom = false;    // page images freed for a wallpaper job

// --- LVGL glue ---------------------------------------------------------------------
uint32_t tickCb() { return panelFrameClockMs(); }

// Posted LVGL frames whose framebuffer the flush task has not released yet.
int s_lvOut = 0;
int s_lvLastIdx = -1;          // framebuffer of the last posted frame
bool s_directPending = false;  // deckPaintDirect rects wait for the next posted frame

void flushCb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  danim(DA_AREA, a->x1 | (a->y1 << 16), a->x2 | (a->y2 << 16));
  panelLvDirty(a->x1, a->y1, a->x2, a->y2);
  if (!lv_display_flush_is_last(d)) {
    lv_display_flush_ready(d);
    return;
  }
  const uint8_t* fb1 = (const uint8_t*)panelLvBuffer(1);
  const int idx = (px >= fb1 && px < fb1 + FRAME_BYTES) ? 1 : 0;
  s_lvLastIdx = idx;
  s_directPending = false;
  panelPostLv(idx, s_gen);
  danim(DA_LVFLUSH, idx);
  s_lvOut++;
}

// Blocking wait instead of LVGL's default busy spin on `flushing`. The flush
// task gives exactly one token per posted frame, and never calls
// lv_display_flush_ready() itself. LVGL draws next into the other buffer, so
// only the older frame must be released: the panel writes frame N while
// LVGL renders N+1 (waiting for N itself halved LVGL animations to 30 fps).
void flushWaitCb(lv_display_t*) {
  while (s_lvOut > 1) {
    if (!panelWaitLvReady(250)) {
      s_waitTimeouts++;
      s_lvOut = 1;
      break;
    }
    s_lvOut--;
  }
}

void lvWriteCb(lv_event_t* e) {
  if (lv_event_get_code(e) == LV_EVENT_REFR_START) {
    const lv_draw_buf_t* active = lv_display_get_buf_active((lv_display_t*)lv_event_get_target(e));
    if (active) panelWaitLvWritable((const uint16_t*)active->data);
  } else {
    panelLvWriteDone();
  }
}

bool deckPaintDirect(const lv_draw_buf_t* bg, int x0, int y0, const lv_area_t* rects, int n) {
  if (s_lvLastIdx < 0 || n <= 0 || !bg || bg->header.cf != LV_COLOR_FORMAT_RGB565) return false;
  const int W = logicalW(), H = logicalH();
  const uint32_t bs = bg->header.stride / 2;
  const uint16_t* src = (const uint16_t*)bg->data;
  // Both buffers: LVGL only syncs the areas it drew itself into the next one.
  for (int i = 0; i < 2; i++) {
    uint16_t* fb = panelLvBuffer(i);
    panelWaitLvWritable(fb);
    for (int k = 0; k < n; k++) {
      const lv_area_t& a = rects[k];
      const int sx1 = LV_MAX(a.x1, -x0), sx2 = LV_MIN(a.x2, W - 1 - x0);
      if (sx1 > sx2) continue;
      for (int y = LV_MAX(a.y1, -y0); y <= a.y2 && y + y0 < H; y++)
        memcpy(fb + (y + y0) * W + sx1 + x0, src + y * bs + sx1, (sx2 - sx1 + 1) * 2);
    }
    panelLvWriteDone();
  }
  for (int k = 0; k < n; k++)
    panelLvDirty(LV_MAX(rects[k].x1 + x0, 0), LV_MAX(rects[k].y1 + y0, 0), LV_MIN(rects[k].x2 + x0, W - 1),
                 LV_MIN(rects[k].y2 + y0, H - 1));
  s_directPending = true;
  return true;
}

void indevRead(lv_indev_t* indev, lv_indev_data_t* data) {
  const TouchPoint p = touchForLvgl();
  // lv_indev_read handles a reset made here before the release, so no click.
  if (p.cancel) lv_indev_reset(indev, nullptr);
  data->point.x = p.x;
  data->point.y = p.y;
  data->state = p.pressed && !frameActive() && !frameLive() ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

// --- Navigation -------------------------------------------------------------------------
void switchTo(int page);
bool slideTo(int page);

// Under s_mux: the strip from the shown page to `target`, which comes in from
// side dir; idxA / idxB are the dot indexes of A and B.
bool beginStripLocked(int target, int dir, bool vertical, int idxCur, int idxTarget, Src& a, Src& b,
                      int& startOff, int& idxA, int& idxB) {
  if (!sh.swipeEnabled || sh.owned || sh.panelOpen || sh.modalOpen || target < 0 || !sh.valid[target] ||
      sh.busy[target])
    return false;
  const int cur = sh.active;
  sh.owned = true;
  sh.gesture = Shared::GEST_PAGE;
  sh.target = target;
  // The live LVGL frame; both carry their page's grid for the cascade.
  const Src live = {nullptr, 0, true, 0, sh.gridCols[cur], sh.gridTop[cur], sh.gridCuts[cur]};
  Src img = sh.src[target];
  img.cols = sh.gridCols[target];
  img.top = sh.gridTop[target];
  img.cuts = sh.gridCuts[target];
  if (dir > 0) {
    a = live;
    b = img;
    startOff = 0;
    idxA = idxCur;
    idxB = idxTarget;
  } else {
    a = img;
    b = live;
    startOff = vertical ? logicalH() : logicalW();
    idxA = idxTarget;
    idxB = idxCur;
  }
  return true;
}

// Slide one column (or, vertical, one page of the column) toward dir through
// the compositor, as a fling would.
bool slideBy(int dir, bool vertical) {
  Src a, b;
  int so, idxA;
  if (!uiTryBeginSwipe(dir, vertical, a, b, so, idxA)) return false;
  if (!compBeginDrag(a, b, so, idxA, vertical)) {
    releaseSwipe();
    return false;
  }
  const int full = vertical ? logicalH() : logicalW();
  compRelease(dir > 0 ? full : 0, SLIDE_MS, (int8_t)dir);
  return true;
}

int pageIndexOf(const String& id) {
  for (int i = 0; i < s_count; i++)
    if (s_pages[i].def && s_pages[i].def->id == id) return i;
  return -1;
}

String activePageId() {
  const int a = sh.active;
  return a >= 0 && a < s_count && s_pages[a].def ? s_pages[a].def->id : String();
}

// The page marked "home" while it is built, else the first page.
int homePage() {
  for (const PageDef& pd : s_cfg.pages)
    if (pd.home) return max(pageIndexOf(pd.id), 0);
  return 0;
}

// "button" pages opened by Go to page, each from the one before (the first from s_btnRoot).
// Each sits next to the page that opened it, so a swipe back returns there (#15).
std::vector<String> s_btnChain;
String s_btnRoot;
uint32_t s_buttonMs = 0;  // when Go to page opened the last one
bool s_buttonArrived = false;
bool s_chainMoved = false;  // the chain changed: the shown pages take their places again

bool buttonPageOpen(const String& id) {
  return std::find(s_btnChain.begin(), s_btnChain.end(), id) != s_btnChain.end();
}

// Only a page that is still a "button" page in the config follows the chain.
bool chainPage(const PageDef& pd) { return pd.when.kind == WHEN_BUTTON && buttonPageOpen(pd.id); }

const String& chainOpener(const String& id) {
  for (size_t k = 1; k < s_btnChain.size(); k++)
    if (s_btnChain[k] == id) return s_btnChain[k - 1];
  return s_btnRoot;
}

// "Below the previous page" in the config.
bool configBelow(const PageDef& pd) {
  for (size_t i = 1; i < s_cfg.pages.size(); i++)
    if (&s_cfg.pages[i] == &pd) return pd.group.length() && pd.group == s_cfg.pages[i - 1].group;
  return false;
}

// Page j of a shown order stacks under page j - 1. Opened button pages are skipped
// when other pages pair up; one stacks only right under its opener.
bool stacksUp(const PageDef* const* v, int j) {
  if (j <= 0) return false;
  if (chainPage(*v[j])) return configBelow(*v[j]) && v[j - 1]->id == chainOpener(v[j]->id);
  int k = j - 1;
  while (k >= 0 && chainPage(*v[k])) k--;
  return k >= 0 && v[j]->group.length() && v[j]->group == v[k]->group;
}

// The shown pages come in config order; this moves the opened button pages to their
// openers. Every page of v stays in it (arrangePages needs a full permutation).
void chainOrder(std::vector<const PageDef*>& v) {
  std::vector<const PageDef*> out, left;
  for (const PageDef* p : v) (chainPage(*p) ? left : out).push_back(p);
  for (const String& id : s_btnChain) {
    for (auto it = left.begin(); it != left.end();) {
      if ((*it)->id != id) {
        ++it;
        continue;
      }
      const PageDef* p = *it;
      it = left.erase(it);
      int at = -1;
      for (int j = 0; j < (int)out.size(); j++)
        if (out[j]->id == chainOpener(id)) at = j;
      int j = at < 0 ? (int)out.size() : at + 1;
      if (!configBelow(*p))  // the column after the opener's
        while (j < (int)out.size() && stacksUp(out.data(), j)) j++;
      out.insert(out.begin() + j, p);
    }
  }
  out.insert(out.end(), left.begin(), left.end());
  v = out;
}

void goToPage(const String& id) {
  if (frameActive() && !s_frameSync) stopGestures();
  // A "button" page not open yet remembers where it was opened from, also one still
  // on screen while the chain waits to close it (#15 review).
  const int shownAt = pageIndexOf(id);
  for (const PageDef& pd : s_cfg.pages)
    if (pd.id == id && pd.when.kind == WHEN_BUTTON && !buttonPageOpen(id) &&
        (shownAt < 0 || s_pages[shownAt].def == &pd)) {
      const String cur = activePageId();
      const auto at = std::find(s_btnChain.begin(), s_btnChain.end(), cur);
      if (at != s_btnChain.end()) {
        s_btnChain.erase(at + 1, s_btnChain.end());
      } else {
        s_btnChain.clear();
        s_btnRoot = cur;
      }
      s_btnChain.push_back(id);
      s_buttonMs = millis();
      s_buttonArrived = false;
      s_chainMoved = true;
      break;
    }
  // A button page not shown yet joins the swipes first; whenSync then slides to it.
  for (int i = 0; i < s_count; i++) {
    if (!s_pages[i].def || s_pages[i].def->id != id) continue;
    const int a = sh.active;
    if (i == a) return;
    if (s_frameSync) {  // under the frame picture: no slide
      switchTo(i);
      return;
    }
    if (s_pageTiles && frameTransition(id)) return;
    const int dc = sh.col[i] - sh.col[a];
    if (dc == 0 && (i - a == 1 || i - a == -1) && slideBy(i - a, true)) return;
    if ((dc == 1 || dc == -1) && sh.colCur[sh.col[i]] == i && slideBy(dc, false)) return;
    if (slideTo(i)) return;
    switchTo(i);  // no image for it: jump
    return;
  }
}

// Shows or hides a tiles page's top bar; the grid takes the freed height.
// The WiFi mark sits left of the clock, which is wider in 12-hour time (#28).
void placeWifi(Page& p) {
  const char* t = lv_label_get_text(p.clock);
  const int w = t && t[0] ? textW(t, lv_obj_get_style_text_font(p.clock, LV_PART_MAIN)) : 38;  // no time yet: the old place
  lv_obj_align(p.wifi, LV_ALIGN_TOP_RIGHT, -(12 + w + 12), 8);
  s_zonesDirty = true;
}

void layoutHeader(Page& p) {
  if (!p.grid) return;
  s_zonesDirty = true;
  const int w = logicalW(), h = logicalH();
  for (lv_obj_t* o : {p.title, p.clock, p.wifi}) {
    if (s_header) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
  const int top = s_header ? HEADER_H : 0;
  lv_obj_set_pos(p.grid, 0, top);
  lv_obj_set_size(p.grid, w, h - top);
  lv_obj_set_style_pad_top(p.grid, s_header ? 2 : 8, 0);
  p.stale = true;
  if (p.glass) bakeGlass(p);  // the tiles moved
}

void placeTiles(const PageDef& def, int orient, std::vector<Cell>& out) {
  const int cols = def.cols[orient] * 2, rows = def.rows[orient] * 2;
  bool used[2 * GRID_MAX][2 * GRID_MAX] = {};
  auto fits = [&](int x, int y, int tw, int th) {
    if (x + tw > cols || y + th > rows) return false;
    for (int yy = y; yy < y + th; yy++)
      for (int xx = x; xx < x + tw; xx++)
        if (used[yy][xx]) return false;
    return true;
  };
  auto take = [&](Cell& c, int x, int y) {
    for (int yy = y; yy < y + c.h; yy++)
      for (int xx = x; xx < x + c.w; xx++) used[yy][xx] = true;
    c.placed = true;
    c.x = x;
    c.y = y;
  };
  out.assign(def.tiles.size(), Cell{false, 0, 0, 2, 2});
  for (size_t i = 0; i < def.tiles.size(); i++) {
    const TilePos& ps = def.tiles[i].pos[orient];
    out[i].w = ps.w;
    out[i].h = ps.h;
    out[i].off = (def.tiles[i].type == TILE_PRINTER && !advSettings.printers) || !def.tiles[i].shown;
    if (!out[i].off && ps.set && fits(ps.x, ps.y, ps.w, ps.h)) take(out[i], ps.x, ps.y);
  }
  for (Cell& c : out) {
    if (c.off) continue;
    for (int y = 0; y < rows && !c.placed; y++)
      for (int x = 0; x < cols && !c.placed; x++)
        if (fits(x, y, c.w, c.h)) take(c, x, y);
  }
}

void onGridHold(lv_event_t* e) {
  const int a = sh.active;  // pages change index when one comes or goes
  if (a < s_count && s_pages[a].grid == lv_event_get_current_target(e)) editGuard([]() { edOpen(sh.active); }, true);
}

// parked: a "when" page that is not shown now, built so it can show at once.
void addTilesPage(const PageDef& def, int page, bool parked) {
  const int w = logicalW(), h = logicalH();
  const int orient = w > h ? ORIENT_LANDSCAPE : ORIENT_PORTRAIT;
  Page& p = s_pages[page];
  p = {};
  p.def = &def;
  p.root = makeRoot(w, h);

  lv_obj_t* t = lv_label_create(p.root);
  p.title = t;
  lv_label_set_text(t, def.name.length() ? def.name.c_str() : def.id.c_str());
  lv_obj_set_style_text_font(t, &deck_font_20, 0);
  lv_obj_set_style_text_color(t, lv_color_hex(C_TITLE), 0);
  lv_obj_set_pos(t, 12, 5);
  p.clock = lv_label_create(p.root);
  lv_label_set_text(p.clock, "");
  lv_obj_set_style_text_color(p.clock, lv_color_hex(C_CLOCK), 0);
  lv_obj_align(p.clock, LV_ALIGN_TOP_RIGHT, -12, 8);
  p.wifi = lv_label_create(p.root);
  lv_label_set_text(p.wifi, LV_SYMBOL_WIFI);
  lv_obj_set_style_text_color(p.wifi, lv_color_hex(C_DIM), 0);
  placeWifi(p);

  // Two tracks per cell: tiles sit and span in half cells. Static descriptor
  // arrays per page (LVGL keeps the pointers).
  const int cols = def.cols[orient] * 2, rows = def.rows[orient] * 2;
  static int32_t colDsc[MAX_PAGES][2 * GRID_MAX + 1];
  static int32_t rowDsc[MAX_PAGES][2 * GRID_MAX + 1];
  for (int i = 0; i < cols; i++) colDsc[page][i] = LV_GRID_FR(1);
  colDsc[page][cols] = LV_GRID_TEMPLATE_LAST;
  for (int i = 0; i < rows; i++) rowDsc[page][i] = LV_GRID_FR(1);
  rowDsc[page][rows] = LV_GRID_TEMPLATE_LAST;

  lv_obj_t* grid = lv_obj_create(p.root);
  p.grid = grid;
  lv_obj_remove_style_all(grid);
  lv_obj_remove_flag(grid, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_layout(grid, LV_LAYOUT_GRID);
  lv_obj_set_grid_dsc_array(grid, colDsc[page], rowDsc[page]);
  lv_obj_set_style_pad_all(grid, 8, 0);
  layoutHeader(p);
  lv_obj_set_style_pad_row(grid, 7, 0);
  lv_obj_set_style_pad_column(grid, 7, 0);

  // Long press on an empty part of the page opens the edit mode.
  lv_obj_add_flag(grid, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(grid, onGridHold, LV_EVENT_LONG_PRESSED, nullptr);

  // Tiles without a cell ("when" not met, no room) are built hidden, so a
  // "when" flip only re-places the page (placePage).
  makeFrames(p);
  std::vector<Cell> cells;
  placeTiles(def, orient, cells);
  for (size_t i = 0; i < cells.size(); i++) {
    const Cell& c = cells[i];
    if (!c.placed && !c.off) Serial.printf("Deck: page '%s' has no room for tile '%s'\n",
                                           def.id.c_str(), def.tiles[i].id.c_str());
    if (def.tiles[i].type == TILE_PRINTER && !advSettings.printers) continue;
    makeTile(grid, def.tiles[i], page, c.placed ? c.x : 0, c.placed ? c.y : 0, c.w, c.h);
    if (c.placed) continue;
    s_tiles.back().off = true;
    lv_obj_add_flag(s_tiles.back().obj, LV_OBJ_FLAG_HIDDEN);
  }
  lv_area_t unused = {};
  placeFrames(p, cells, unused);

  p.snap = parked ? nullptr : lv_draw_buf_create(w, h, LV_COLOR_FORMAT_RGB565, 0);
  p.stale = true;
}

// The page's built tiles take the cells its "when" conditions give them now.
// The glass is baked again only where a tile came, went or moved.
void placePage(int page) {
  Page& p = s_pages[page];
  const PageDef& def = *p.def;
  std::vector<Cell> cells;
  placeTiles(def, logicalW() > logicalH() ? ORIENT_LANDSCAPE : ORIENT_PORTRAIT, cells);
  struct Was {
    TileRt* r;
    bool off;
    lv_area_t a;
  };
  std::vector<Was> was;
  for (TileRt& r : s_tiles) {
    if (r.page != page) continue;
    const Cell& c = cells[r.def - def.tiles.data()];
    lv_obj_t* t = r.obj;
    was.push_back({&r, r.off, {}});
    lv_obj_get_coords(t, &was.back().a);
    if (c.placed && (lv_obj_get_style_grid_cell_column_pos(t, LV_PART_MAIN) != c.x ||
                     lv_obj_get_style_grid_cell_row_pos(t, LV_PART_MAIN) != c.y ||
                     lv_obj_get_style_grid_cell_column_span(t, LV_PART_MAIN) != c.w ||
                     lv_obj_get_style_grid_cell_row_span(t, LV_PART_MAIN) != c.h))
      lv_obj_set_grid_cell(t, LV_GRID_ALIGN_STRETCH, c.x, c.w, LV_GRID_ALIGN_STRETCH, c.y, c.h);
    if (c.placed != r.off) continue;
    r.off = !c.placed;
    showObj(t, c.placed);
  }
  lv_obj_update_layout(p.root);
  lv_area_t rc, changed = {LV_COORD_MAX, LV_COORD_MAX, LV_COORD_MIN, LV_COORD_MIN};
  lv_obj_get_coords(p.root, &rc);
  auto add = [&](const lv_area_t& a) {
    changed = {LV_MIN(changed.x1, a.x1 - rc.x1), LV_MIN(changed.y1, a.y1 - rc.y1),
               LV_MAX(changed.x2, a.x2 - rc.x1), LV_MAX(changed.y2, a.y2 - rc.y1)};
  };
  for (const Was& k : was) {
    lv_area_t now;
    lv_obj_get_coords(k.r->obj, &now);
    const bool same = now.x1 == k.a.x1 && now.y1 == k.a.y1 && now.x2 == k.a.x2 && now.y2 == k.a.y2;
    if (k.off == k.r->off && (k.off || same)) continue;
    if (!k.off) add(k.a);
    if (!k.r->off) add(now);
  }
  placeFrames(p, cells, changed);
  if (changed.x1 > changed.x2) return;
  // A failed bake is tried again as a wallpaper bake (tickWallpaper).
  if (s_theme == THEME_GLASS && !p.wallBake && wallBlur() && !bakeGlass(p, &changed)) p.wallBake = true;
  p.stale = true;
  s_zonesDirty = true;
}

// The shown pages as swipe columns (adjacent pages of one group), page `active` up.
void setColumns(int active) {
  const PageDef* defs[MAX_PAGES];
  bool joins[MAX_PAGES];
  for (int i = 0; i < s_count; i++) defs[i] = s_pages[i].def;
  for (int i = 0; i < s_count; i++) joins[i] = stacksUp(defs, i);
  // A swipe back from an opened button page in its own column lands on its opener.
  int opener[MAX_PAGES];
  for (int i = 0; i < s_count; i++)
    opener[i] = chainPage(*defs[i]) ? pageIndexOf(chainOpener(defs[i]->id)) : -1;
  portENTER_CRITICAL(&s_mux);
  sh.count = s_count;
  sh.active = active;
  sh.nCols = 0;
  for (int i = 0; i < s_count; i++) {
    if (!joins[i]) {
      sh.colFirst[sh.nCols] = i;
      sh.colLen[sh.nCols] = 0;
      sh.colCur[sh.nCols] = i;
      sh.nCols++;
    }
    sh.col[i] = sh.nCols - 1;
    sh.colLen[sh.nCols - 1]++;
  }
  for (int i = 0; i < s_count; i++)
    if (opener[i] >= 0 && sh.col[opener[i]] != sh.col[i]) sh.colCur[sh.col[opener[i]]] = opener[i];
  sh.colCur[sh.col[active]] = active;
  portEXIT_CRITICAL(&s_mux);
}

// A "when" printer has power; "*" = any printer.
bool whenPowered(const WhenDef& w) {
  if (w.printer != "*") return printerPowered(w.printer);
  for (const PrinterDef& d : s_cfg.printers)
    if (printerPowered(d.id)) return true;
  return false;
}

// Not built: a page shown with a printer that has no power (it would only hold RAM),
// and with printers switched off a printer's own page, at least half printer tiles.
bool pageUnbuilt(const PageDef& pd) {
  if (pd.when.kind == WHEN_PRINTER && !whenPowered(pd.when)) return true;
  if (advSettings.printers || !pd.printer.length()) return false;
  size_t n = 0;
  for (const TileDef& t : pd.tiles) n += t.type == TILE_PRINTER;
  return n && 2 * n >= pd.tiles.size();
}

bool printerPage(const PageDef& pd) { return pd.printer.length() || pd.when.kind == WHEN_PRINTER; }

void buildPages() {
  fxQuiet(true);  // tiles get their first state: no animations
  s_prnFree = false;  // the build follows the printers' power as it is now
  s_prnBuildAt = 0;
  glassBakeStop();
  const int w = logicalW();
  if (s_theme == THEME_GLASS) wallLoad(w, logicalH(), dispSettings.glassBlur, dispSettings.glassDim);
  else wallFree();
  s_count = 0;
  photoConfig();
  climateTileFlush();  // the tiles are about to be rebuilt under the pending slot's index
  s_tiles.clear();
  s_frames.clear();
  s_zonesDirty = true;
  s_tiles.reserve(64);
  whenApply();
  int keep = -1;
  s_prnPagesUp = false;
  std::vector<const PageDef*> order;
  for (const PageDef& pd : s_cfg.pages) {
    if ((int)order.size() >= MAX_PAGES) break;
    if (pageUnbuilt(pd)) continue;
    if (pd.shown) order.push_back(&pd);
  }
  chainOrder(order);
  s_chainMoved = false;
  for (const PageDef* pd : order) {
    if (printerPage(*pd)) s_prnPagesUp = true;
    if (s_keepPage.length() && pd->id == s_keepPage) keep = s_count;
    addTilesPage(*pd, s_count++, false);
  }
  s_built = s_count;
  for (const PageDef& pd : s_cfg.pages) {
    if (s_built >= MAX_PAGES) break;
    if (pd.shown || pageUnbuilt(pd)) continue;
    addTilesPage(pd, s_built++, true);
  }
  const bool byId = s_keepPage.length() > 0;
  s_keepPage = "";

  portENTER_CRITICAL(&s_mux);
  sh.count = s_count;
  sh.owned = false;
  for (int i = 0; i < MAX_PAGES; i++) { sh.valid[i] = false; sh.busy[i] = false; }
  const int active = byId ? (keep >= 0 ? keep : 0) : sh.active < s_count ? sh.active : 0;
  portEXIT_CRITICAL(&s_mux);
  setColumns(active);

  setPager(active);
  // Inactive pages wait just off the right edge: they keep their layout and
  // can be snapshotted, but their invalidations are clipped away.
  for (int i = 0; i < s_built; i++) lv_obj_set_pos(s_pages[i].root, i == active && i < s_count ? 0 : w, 0);
  unsigned baked = 0, reused = 0;
  uint32_t bakeMs = 0;
  if (s_theme == THEME_GLASS) {
    for (int i = 0; i < s_built; i++) {
      Page& p = s_pages[i];
      std::vector<uint32_t> key = glassKey(p);
      if (key.empty()) continue;
      for (GlassCacheEntry& c : s_glassCache) {
        if (!c.buffer || c.id != p.def->id || c.key != key) continue;
        p.glass = c.buffer;
        c.buffer = nullptr;
        p.glassKey.swap(key);
        lv_obj_set_style_bg_image_src(p.root, p.glass, 0);
        autoTextPage(p);
        lv_obj_invalidate(p.root);
        p.stale = true;
        reused++;
        break;
      }
    }
  }
  // Drop removed or changed pages before allocating any replacement bakes.
  clearGlassCache();
  if (s_theme == THEME_GLASS) {
    for (int i = 0; i < s_built; i++) {
      if (s_pages[i].glass) continue;
      const uint32_t start = millis();
      if (bakeGlass(s_pages[i])) baked++;
      bakeMs += millis() - start;
    }
  }
  Serial.printf("Deck: glass %u baked, %u reused, %lu ms\n", baked, reused, (unsigned long)bakeMs);
  s_lastMinute = -1;
  s_lastWifi = -1;
  buildQuickPanel();
  collectEntities();
  tweenTrim();
  fxQuiet(false);
}

void setPager(int page) {
  if (!s_pageDots) return panelSetPager(1, 0, 1, 0);
  const int c = sh.col[page];
  panelSetPager(sh.nCols, c, sh.colLen[c], page - sh.colFirst[c]);
}

void bandCancel();
void demoStop();

void destroyPages(bool keepGlass = false) {
  demoStop();
#if BOARD_HAS_ENCODER
  encoderClearTiles(true);
#endif
  bandCancel();
  glassBakeRelease();
  clearGlassCache();
  edClose();
  notifyTeardown();  // before the icon fonts it uses are freed
  closeModal();
  destroyQuickPanel();
  for (int i = 0; i < s_built; i++) {
    Page& p = s_pages[i];
    if (keepGlass && s_theme == THEME_GLASS && p.glass && p.def && !p.glassKey.empty()) {
      GlassCacheEntry& c = s_glassCache[i];
      c.id = p.def->id;  // the config may be replaced before buildPages
      c.key.swap(p.glassKey);
      c.buffer = p.glass;
      p.glass = nullptr;
    }
    if (s_pages[i].root) lv_obj_delete(s_pages[i].root);
    if (s_pages[i].snap) lv_draw_buf_destroy(s_pages[i].snap);
    if (s_pages[i].glass) lv_draw_buf_destroy(s_pages[i].glass);
    s_pages[i] = {};
  }
  s_count = s_built = 0;
  climateTileFlush();  // a pending tile setpoint has no tile to show on now
  for (TileRt& r : s_tiles) {
    r.art.reset();
    r.photoArt.reset();
    if (r.pts) lv_free(r.pts);
    sparkFree(r.spark);
    vizFree(r.vz);
    wxFree(r.wx);
    animFree(r.anim);
    clockFxFree(r.cfx);
    prnFxFree(r.pfx);
  }
  s_tiles.clear();
  s_frames.clear();
  portENTER_CRITICAL(&s_mux);
  sh.count = 0;
  for (int i = 0; i < MAX_PAGES; i++) sh.valid[i] = false;
  portEXIT_CRITICAL(&s_mux);
}

void syncSwipeZones() {
  const int a = sh.active;
  if (!s_zonesDirty && a == s_zonesPage) return;
  s_zonesDirty = false;
  s_zonesPage = a;
  Shared::Zone z[MAX_PAGE_TILES];
  int n = 0;
  if (a >= 0 && a < s_count && s_pages[a].root) {
    lv_obj_update_layout(s_pages[a].root);
    lv_area_t root;
    lv_obj_get_coords(s_pages[a].root, &root);
    for (const TileRt& r : s_tiles) {
      // A slider tile, or the volume row of a Now playing tile.
      const bool vol = r.def->type == TILE_MEDIA && r.volBar && !lv_obj_has_flag(r.volBar, LV_OBJ_FLAG_HIDDEN);
      if (r.page != a || r.off || (!r.fill && !vol) || n == MAX_PAGE_TILES) continue;
      lv_area_t t;
      lv_obj_get_coords(r.obj, &t);
      if (vol) lv_obj_get_coords(r.volBar, &t);
      z[n++] = {(int16_t)(t.x1 - root.x1), (int16_t)(t.y1 - root.y1), (int16_t)(t.x2 - root.x1),
                (int16_t)(t.y2 - root.y1), !vol};
    }
  }
  portENTER_CRITICAL(&s_mux);
  memcpy(sh.zones, z, sizeof(Shared::Zone) * n);
  sh.nZones = n;
  portEXIT_CRITICAL(&s_mux);
}

void switchTo(int page) {
  const int w = logicalW();
  const int old = sh.active;
  if (page == old || page < 0 || page >= s_count) return;
#if BOARD_HAS_ENCODER
  encoderClearTiles();
#endif
  lv_obj_set_x(s_pages[old].root, w);
  lv_obj_set_x(s_pages[page].root, 0);
  portENTER_CRITICAL(&s_mux);
  sh.active = page;
  sh.colCur[sh.col[page]] = page;
  portEXIT_CRITICAL(&s_mux);
  setPager(page);
  s_gen++;
  // New neighbours; cheap to re-take, and the page we left changed state.
  for (int i = 0; i < s_count; i++) s_pages[i].stale = true;
  qpMarkPageStale();  // Glass: the panel frosts the new page
}

void releaseSwipe() {
  portENTER_CRITICAL(&s_mux);
  sh.owned = false;
  portEXIT_CRITICAL(&s_mux);
}

// Before the page images are freed: no gesture may take them any more, and
// one the touch task (other core) took just before gets time to reach the
// compositor, so panelQuiesce cancels it.
void stopGestures() {
  if (frameActive() && !s_frameSync) {
    frameAbort();
    presenceWake();
  }
  portENTER_CRITICAL(&s_mux);
  for (int i = 0; i < MAX_PAGES; i++) sh.valid[i] = false;
  sh.panelValid = false;
  portEXIT_CRITICAL(&s_mux);
  vTaskDelay(2);
  panelQuiesce();
  releaseSwipe();
}

// After stopGestures: the photo frame needs their PSRAM; snapPage takes them again.
void freePageImages() {
  bandCancel();
  for (int i = 0; i < s_built; i++) {
    if (!s_pages[i].snap) continue;
    lv_draw_buf_destroy(s_pages[i].snap);
    s_pages[i].snap = nullptr;
    s_pages[i].stale = true;
  }
}

bool bandRun(uint32_t now);
bool bandStart(int pick);
bool s_animDrewPass = false;  // this loop pass drew an animation frame

// The pages one gesture away: next / previous column, then below and above in this one. -1 = none.
struct NearPages {
  int p[4];
  explicit NearPages(int a) {
    const int c = sh.col[a];
    p[0] = c + 1 < sh.nCols ? sh.colCur[c + 1] : -1;
    p[1] = c > 0 ? sh.colCur[c - 1] : -1;
    p[2] = a + 1 < s_count && sh.col[a + 1] == c ? a + 1 : -1;
    p[3] = a > 0 && sh.col[a - 1] == c ? a - 1 : -1;
  }
  bool has(int i) const { return i >= 0 && (i == p[0] || i == p[1] || i == p[2] || i == p[3]); }
};

bool freeFarImage(bool nearToo, int keep);
constexpr uint32_t DAILY_ROOM_MS = 5000;  // since the last touch

// A pass already this long leaves image work to a later one, for at most
// PASS_DEFER_MS: on busy pages most passes are long.
constexpr uint32_t PASS_BUSY_US = 40000, PASS_DEFER_MS = 300;
bool passBusy(uint32_t now) {
  static uint32_t since = 0, last = 0;
  if (now - last > 100) since = 0;  // not asked in a row: a new wait
  last = now;
  if (micros() - s_passT0 <= PASS_BUSY_US) {
    since = 0;
    return false;
  }
  if (!since) since = now | 1;
  if (now - since < PASS_DEFER_MS) return true;
  since = 0;
  return false;
}

void refreshOneSnapshot() {
  if (touchIsDown() || compMode() != COMP_NONE) return;
  if (s_wallRoom && wallJobRunning()) return;  // its buffers are being allocated
  s_wallRoom = false;
  // Daily pictures take 2 MB and more each while they are made: with nobody at
  // the screen they get the room of the swipe images, one a pass.
  if (BOARD_WALL_ROOM_FROM_PAGES && dailyRunning() && millis() - touchLastActivity() >= DAILY_ROOM_MS) {
    freeFarImage(true, -1);
    return;
  }
  const uint32_t now = millis();
  if (!s_qp.open && passBusy(now)) return;
  if (bandRun(now)) return;
  if (now - s_lastSnapMs < SNAP_SPACING_MS) return;
  // An open panel is what the next gesture slides; it goes first. So does a
  // panel with no image or an old one: busy pages (a print, gliding charts)
  // are always due and would keep it from ever opening.
  portENTER_CRITICAL(&s_mux);
  const bool panelOk = sh.panelValid;
  portEXIT_CRITICAL(&s_mux);
  if (s_qp.stale && (s_qp.open || !panelOk || now - s_panelSnapMs >= PANEL_SNAP_MS) && refreshPanelSnapshot()) {
    s_panelSnapMs = now;
    return;
  }
  const int a = sh.active;
  int pick = -1;
  const NearPages nearPages(a);  // these first
  const int* order = nearPages.p;
  // The shown page swipes from the live frame; only closing the panel slides
  // off its image (showPanel marks it), so then it goes first. Pages further
  // away get a fresh image when goToPage slides to them, so their old one stands.
  auto near = [&](int p) { return p == a || nearPages.has(p); };
  auto due = [&](int p) {
    return p >= 0 && s_pages[p].stale && !s_pages[p].wallBake && (p != a || s_qp.open) && (!sh.valid[p] || near(p)) &&
           (s_pages[p].snap || now - s_pages[p].snapMs >= SNAP_RETRY_MS);
  };
  if (s_qp.open && due(a)) pick = a;
  // A page without an image cannot be swiped to at all. Nor should a page
  // just jumped next to show an image from when it was far (not refreshed).
  const bool anim = lv_anim_count_running() > 0;
  for (int k = 0; k < 4 && pick < 0; k++)
    if (due(order[k]) && (!sh.valid[order[k]] || (!anim && now - s_pages[order[k]].snapMs > NEAR_SNAP_MAX_MS)))
      pick = order[k];
  for (int p = 0; p < s_count && pick < 0; p++)
    if (due(p) && !sh.valid[p]) pick = p;
  // A whole page snapshot stalls gliding charts and tile effects for about
  // 45 ms: meanwhile, one image every few seconds, the oldest first so none is starved.
  const bool busy = now - s_sparkPaintMs < 1000 || anim;
  if (pick < 0 && busy) {
    if (now - s_lastSnapMs < SPARK_SNAP_MS) return;
    for (int p = 0; p < s_count; p++)
      if (due(p) && (pick < 0 || (int32_t)(s_pages[p].snapMs - s_pages[pick].snapMs) < 0)) pick = p;
  }
  for (int k = 0; k < 4 && pick < 0; k++)
    if (due(order[k])) pick = order[k];
  for (int p = 0; p < s_count && pick < 0; p++)
    if (due(p)) pick = p;
  if (pick < 0) {
    if (s_qp.stale) s_panelSnapMs = now;
    refreshPanelSnapshot();
    return;
  }
  if (busy && bandStart(pick)) return;
  snapPage(pick);
}

// lv_snapshot_take_to_draw_buf (LVGL 9.5) limited to rows y0..y1 of obj.
static void snapBand(lv_obj_t* obj, lv_draw_buf_t* buf, int32_t y0, int32_t y1) {
  lv_area_t all;
  lv_obj_get_coords(obj, &all);
  lv_area_t clip = all;
  clip.y1 = all.y1 + y0;
  clip.y2 = all.y1 + y1;
  lv_layer_t layer;
  lv_layer_init(&layer);
  layer.draw_buf = buf;
  layer.buf_area = {all.x1, all.y1, all.x1 + (int32_t)buf->header.w - 1, all.y1 + (int32_t)buf->header.h - 1};
  layer.color_format = LV_COLOR_FORMAT_RGB565;
  layer._clip_area = clip;
  layer.phy_clip_area = clip;
  lv_draw_unit_send_event(NULL, LV_EVENT_CHILD_CREATED, &layer);
  lv_display_t* dispOld = lv_refr_get_disp_refreshing();
  lv_display_t* disp = lv_obj_get_display(obj);
  lv_layer_t* layerOld = disp->layer_head;
  disp->layer_head = &layer;
  lv_refr_set_disp_refreshing(disp);
  lv_obj_redraw(&layer, obj);
  layer.all_tasks_added = true;
  while (layer.draw_task_head) {
    lv_draw_dispatch_wait_for_request();
    lv_draw_dispatch();
  }
  disp->layer_head = layerOld;
  lv_refr_set_disp_refreshing(dispOld);
  lv_draw_unit_send_event(NULL, LV_EVENT_SCREEN_LOAD_START, &layer);
  lv_draw_unit_send_event(NULL, LV_EVENT_CHILD_DELETED, &layer);
}

// While tiles animate, a page image is redrawn in bands, one after each
// animation frame, in place: a whole snapshot would stall the animation, and
// a second image buffer costs PSRAM the wallpaper needs (7B). A swipe meanwhile
// may show older and newer bands of the same page.
constexpr int SNAP_BANDS = 6;
struct BandSnap {
  int page = -1;
  int band = 0;
  uint32_t ms = 0;
};
BandSnap s_band;

void bandCancel() {
  if (s_band.page >= 0 && s_band.page < s_count) s_pages[s_band.page].stale = true;
  s_band.page = -1;
}

void bandStep();

bool bandStart(int pick) {
  Page& pg = s_pages[pick];
  if (!pg.snap || lv_snapshot_reshape_draw_buf(pg.root, pg.snap) != LV_RESULT_OK) return false;
  s_band.page = pick;
  s_band.band = 0;
  pg.stale = false;  // a change while the bands run makes it stale again
  bandStep();
  return true;
}

bool bandRun(uint32_t now) {
  if (s_band.page < 0) return false;
  if (s_animDrewPass || now - s_band.ms >= SNAP_SPACING_MS) bandStep();
  return true;
}

void bandStep() {
  Page& pg = s_pages[s_band.page];
  const int32_t h = (int32_t)pg.snap->header.h;
  const uint32_t t0 = micros();
  snapBand(pg.root, pg.snap, h * s_band.band / SNAP_BANDS, h * (s_band.band + 1) / SNAP_BANDS - 1);
  const uint32_t dt = micros() - t0;
  if (dt > s_snapUsMax) s_snapUsMax = dt;
  s_band.ms = millis();
  if (++s_band.band < SNAP_BANDS) return;
  const int p = s_band.page;
  portENTER_CRITICAL(&s_mux);
  sh.src[p] = {(const uint16_t*)pg.snap->data, (uint16_t)(pg.snap->header.stride / 2), true};
  sh.valid[p] = true;
  portEXIT_CRITICAL(&s_mux);
  s_band.page = -1;
  pg.snapMs = s_lastSnapMs = millis();
}

// Drops the swipe image of the page furthest from the shown one; it is taken
// again when there is room. Never the image of `keep`.
bool freeFarImage(bool nearToo, int keep) {
  const int a = sh.active;
  const NearPages near(a);
  int pick = -1, far = 0;
  for (int i = 0; i < s_count; i++) {
    if (i == a || i == keep || !s_pages[i].snap || (!nearToo && near.has(i))) continue;
    const int d = (near.has(i) ? 0 : MAX_PAGES * MAX_PAGES) + abs(sh.col[i] - sh.col[a]) * MAX_PAGES + abs(i - a);
    if (d > far) {
      far = d;
      pick = i;
    }
  }
  if (pick < 0) return false;
  portENTER_CRITICAL(&s_mux);
  const bool owned = sh.owned;  // a swipe may be reading it
  if (!owned) sh.valid[pick] = false;
  portEXIT_CRITICAL(&s_mux);
  if (owned) return false;
  if (s_band.page == pick) bandCancel();
  Page& pg = s_pages[pick];
  lv_draw_buf_destroy(pg.snap);
  pg.snap = nullptr;
  pg.stale = true;
  pg.snapMs = millis();
  return true;
}

bool snapPage(int pick, bool needed) {
  Page& pg = s_pages[pick];
  // A page that just came has none yet; with PSRAM short it is tried again later.
  auto make = [] { return lv_draw_buf_create(logicalW(), logicalH(), LV_COLOR_FORMAT_RGB565, 0); };
  if (!pg.snap) pg.snap = make();
  // Without an image the page cannot be swiped to: one further away gives its room.
  if (!pg.snap && (needed || NearPages(sh.active).has(pick)) && freeFarImage(false, pick)) pg.snap = make();
  if (!pg.snap) {
    pg.snapMs = millis();
    return false;
  }

  portENTER_CRITICAL(&s_mux);
  const bool owned = sh.owned;
  if (!owned) sh.busy[pick] = true;
  portEXIT_CRITICAL(&s_mux);
  if (owned) return false;

  const uint32_t t0 = micros();
  lv_snapshot_reshape_draw_buf(pg.root, pg.snap);
  const bool ok = lv_snapshot_take_to_draw_buf(pg.root, LV_COLOR_FORMAT_RGB565, pg.snap) == LV_RESULT_OK;
  const uint32_t dt = micros() - t0;
  if (dt > s_snapUsMax) s_snapUsMax = dt;

  portENTER_CRITICAL(&s_mux);
  sh.busy[pick] = false;
  sh.valid[pick] = ok;
  if (ok) sh.src[pick] = {(const uint16_t*)pg.snap->data, (uint16_t)(pg.snap->header.stride / 2), true};
  portEXIT_CRITICAL(&s_mux);
  pg.stale = !ok;
  pg.snapMs = s_lastSnapMs = millis();
  return ok;
}

// Slide from the shown page straight to page i (goToPage further than one
// gesture): its image is taken first if it is old, about one snapshot of delay.
bool slideTo(int i) {
  const int a = sh.active;
  if (i == a || s_pages[i].wallBake) return false;
  if (s_pages[i].stale || !sh.valid[i]) {
    if (s_band.page == i) bandCancel();
    if (!snapPage(i, true)) return false;
  }
  const int c = sh.col[a], ci = sh.col[i];
  const bool vertical = c == ci;
  const int dir = vertical ? (i > a ? 1 : -1) : (ci > c ? 1 : -1);
  const int idxCur = vertical ? a - sh.colFirst[c] : c;
  const int idxTarget = vertical ? i - sh.colFirst[c] : ci;
  Src sa, sb;
  int so, idxA, idxB;
  portENTER_CRITICAL(&s_mux);
  const bool ok = beginStripLocked(i, dir, vertical, idxCur, idxTarget, sa, sb, so, idxA, idxB);
  portEXIT_CRITICAL(&s_mux);
  if (!ok) return false;
  if (!compBeginDrag(sa, sb, so, idxA, vertical, idxB)) {
    releaseSwipe();
    return false;
  }
  compRelease(dir > 0 ? (vertical ? logicalH() : logicalW()) : 0, SLIDE_MS, (int8_t)dir);
  return true;
}

void bakeWallpaperPage(int index) {
  Page& p = s_pages[index];
  const uint32_t start = millis();
  if (!bakeGlass(p)) {
    lv_obj_set_style_bg_image_src(p.root, wallSharp(), 0);
    lv_obj_invalidate(p.root);
  }
  p.wallBake = false;
  p.stale = true;
  Serial.printf("Deck: wallpaper page %d bake %lu ms\n", index, (unsigned long)(millis() - start));
}

// underFrame: the photo frame covers the pages; with the screen dark the deck is not seen either.
void tickWallpaper(bool underFrame) {
  const bool hidden = underFrame || displaySleepingForTouch() || manualDisplayOff() || !currentBacklightLevel();
  const bool safe = s_count && s_theme == THEME_GLASS && getScreenState() == SCREEN_DECK &&
                    !touchIsDown() && !s_qp.open && !s_modalCard && !s_ed.root &&
                    s_ed.pending == EditState::P_NONE && compMode() == COMP_NONE && !sh.owned;
  const bool idle = hidden || millis() - touchLastActivity() >= WALL_IDLE_MS;
  bool automatic;
  if (wallNeedsRoom(automatic) && safe && !underFrame && (idle || !automatic)) {
    const uint32_t start = millis();
    stopGestures();
    s_keepPage = activePageId();
    destroyPages();
    buildPages();
    s_gen++;
    lv_obj_invalidate(lv_screen_active());
    Serial.printf("Deck: pages rebuilt for the wallpaper, %lu ms\n", (unsigned long)(millis() - start));
    return;
  }
  bool baking = false;
  for (int i = 0; i < s_built; i++) baking |= s_pages[i].wallBake;
  // A job starts only when safe: no card is open, so its two screen sized
  // buffers can make room for the new wallpaper.
  auto makeRoom = [](bool picture) {
    cardUnderFree();
    fxCardPicFree();
    // Small PSRAM with printer pages up: the new picture needs the page images' room.
    // The commit invalidates them anyway; under the frame they are freed already.
    if (picture && BOARD_WALL_ROOM_FROM_PAGES && s_prnPagesUp && !frameActive()) {
      stopGestures();
      freePageImages();
      s_wallRoom = true;
    }
  };
  if (wallPoll(logicalW(), logicalH(), idle, safe && !baking, makeRoom, hidden)) {
    s_frameSync = underFrame;  // the frame stays up
    stopGestures();
    s_frameSync = false;
    for (int i = 0; i < s_count; i++) s_pages[i].stale = true;
    // A touch may have started while the compositor was being quiesced.
    if (!wallPoll(logicalW(), logicalH(), hidden || millis() - touchLastActivity() >= WALL_IDLE_MS, !touchIsDown(),
                  nullptr, hidden))
      return;
    glassBakeStop();
    wallCommit();
    for (int i = 0; i < s_built; i++) s_pages[i].wallBake = true;
    return;
  }
  if (!baking) {
    glassBakeRelease();
    return;
  }
  if (!safe) return;
  // One page at a time on a worker, the shown page first.
  auto shown = [](int page) {
    if (page != sh.active) return;
    qpMarkPageStale();
    ++s_gen;
  };
  int page;
  uint32_t ms;
  if (glassBakeTake(page, ms)) {
    if (page < 0) return;
    s_pages[page].wallBake = false;
    Serial.printf("Deck: wallpaper page %d bake %lu ms\n", page, (unsigned long)ms);
    shown(page);
    return;
  }
  if (glassBakeRunning()) return;
  int next = sh.active;
  for (int i = 0; i < s_built && !s_pages[next].wallBake; i++) next = i;
  Page& p = s_pages[next];
  if (!p.glassKey.empty() && p.glassKey == glassKey(p)) {
    p.wallBake = false;  // baked meanwhile (its tiles moved)
    shown(next);
    return;
  }
  if (glassBakeStart(next)) return;
  bakeWallpaperPage(next);
  shown(next);
}

// Frame wake: the page that flies back in shows the wallpaper made under the picture.
void wallpaperWake() {
  if (s_theme != THEME_GLASS || sh.active >= s_built || !s_pages[sh.active].wallBake) return;
  glassBakeStop();
  bakeWallpaperPage(sh.active);
}

// The colon of the shown page's clocks blinks with the second; other pages
// keep it lit, so their images stay valid.
void blinkClocks() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  const bool lit = tv.tv_sec < 1609459200 || tv.tv_usec < 500000;
  for (TileRt& r : s_tiles) {
    if (!r.colon) continue;
    const bool on = lit || r.page != sh.active;
    if (on == r.colonLit) continue;
    r.colonLit = on;
    lv_obj_set_style_text_opa(r.colon, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    if (r.page != sh.active) markPageStale(r.page);
  }
}

// Header clock and WiFi indicator, checked once a second; page images are
// only marked stale when something visible changed.
void updateHeaders() {
  const uint32_t now = millis();
  if (now - s_lastClockCheck < 1000) return;
  s_lastClockCheck = now;
  for (TileRt& r : s_tiles) if (r.def->type == TILE_MEDIA) mediaTick(r);
  const int wifi = WiFi.status() == WL_CONNECTED ? 1 : 0;
  if (wifi != s_lastWifi) {
    s_lastWifi = wifi;
    for (int i = 0; i < s_built; i++) {
      if (!s_pages[i].wifi) continue;
      lv_obj_set_style_text_color(s_pages[i].wifi, lv_color_hex(wifi ? C_OK : C_DIM), 0);
      s_pages[i].stale = true;
    }
  }
  const time_t epoch = time(nullptr);
  if (epoch < 1609459200) return;  // not synced yet
  struct tm lt;
  localtime_r(&epoch, &lt);
  const int minute = lt.tm_hour * 60 + lt.tm_min;
  if (minute == s_lastMinute) return;
  s_lastMinute = minute;
  char buf[12];
  if (netSettings.use24h) snprintf(buf, sizeof(buf), "%02d:%02d", lt.tm_hour, lt.tm_min);
  else snprintf(buf, sizeof(buf), "%d:%02d %s", (lt.tm_hour + 11) % 12 + 1, lt.tm_min,
                lt.tm_hour < 12 ? "AM" : "PM");
  for (int i = 0; i < s_built; i++) {
    if (!s_pages[i].clock) continue;
    lv_label_set_text(s_pages[i].clock, buf);
    placeWifi(s_pages[i]);
    s_pages[i].stale = true;
  }
  for (TileRt& r : s_tiles)
    if (r.def->type == TILE_CLOCK) applyClock(r);
}

// Pages are rebuilt only once nothing is in the user's hands.
bool canRebuild() { return !touchIsDown() && !s_ed.root && !s_modalCard && !s_qp.open; }

extern String s_autoFrom;

// The shown page stays by id, even when pages before it come or go. buildPages takes the
// conditions as they are, so whenSync never sees an "auto" page appear here: it slides now.
void rebuildPages() {
  stopGestures();
  const String cur = activePageId();
  std::vector<String> autoTo;
  for (const PageDef& pd : s_cfg.pages)
    if (pd.autoShow && pageIndexOf(pd.id) < 0) autoTo.push_back(pd.id);
  s_keepPage = cur;
  destroyPages(true);
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
  for (const String& id : autoTo) {
    if (pageIndexOf(id) < 0) continue;
    s_autoFrom = cur;
    autoNavTo(id);
    break;
  }
}

int builtIndexOf(const PageDef& pd);
constexpr uint32_t PRN_BUILD_DELAY_MS = 2500;

// Plugs power the printers; a page shown with a printer is built once it has power
// (whenSync shows and hides it). Built after PRN_BUILD_DELAY_MS, so the tapped plug
// toggle ends its animation before the rebuild stalls the loop (~1 s on the 7B).
// True when the pages were rebuilt.
bool printerPages() {
  bool missing = false, off = false;
  for (const PageDef& pd : s_cfg.pages) {
    if (pd.when.kind != WHEN_PRINTER) continue;
    const bool on = whenPowered(pd.when);
    if (builtIndexOf(pd) >= 0) {
      off |= !on;
    } else if (on) {
      missing = true;
    }
  }
  s_prnFree = off;
  if (!missing) s_prnBuildAt = 0;
  else if (!s_prnBuildAt) s_prnBuildAt = (millis() + (s_frameSync ? 0 : PRN_BUILD_DELAY_MS)) | 1;
  if (s_prnBuildAt && (s_frameSync || (int32_t)(millis() - s_prnBuildAt) >= 0)) {
    rebuildPages();
    return true;
  }
  return false;
}

// A page whose printer went off stays built, hidden, until nobody looks: the screen
// is dark or the photo frame comes up. The rebuild then frees it.
void printerFreeHidden() {
  if (!s_prnFree || !canRebuild() || compMode() != COMP_NONE || sh.owned) return;
  // Not while it is the page shown: whenSync leaves it first, back where "auto" came from.
  const PageDef* d = sh.active < s_count ? s_pages[sh.active].def : nullptr;
  if (d && d->when.kind == WHEN_PRINTER && !whenPowered(d->when)) return;
  rebuildPages();
}

void printerSync() {
  if (printersPowerSync(s_cfg)) s_prnRebuild = true;
  if ((s_prnRebuild || s_prnBuildAt) && canRebuild() && compMode() == COMP_NONE) {
    s_prnRebuild = false;
    if (printerPages()) return;
  }
  if (s_prnFree && (displaySleepingForTouch() || manualDisplayOff() || !currentBacklightLevel())) {
    printerFreeHidden();
    if (!s_prnFree) return;
  }
  // Auto AMS climate tiles take turns between drying units each minute.
  static uint32_t s_prnMinute = 0;
  if (millis() / 60000 != s_prnMinute) {
    s_prnMinute = millis() / 60000;
    for (TileRt& r : s_tiles)
      if (r.def->type == TILE_PRINTER && r.def->show == PS_AMS_CLIMATE && !r.def->amsUnit) applyPrinterToTile(r);
  }
  const uint32_t v = printersVersion();
  const bool graceOver = s_prnGraceAt && (int32_t)(millis() - s_prnGraceAt) >= 0;
  if (v == s_prnSeen && !graceOver) return;
  if (graceOver) s_prnGraceAt = 0;
  s_prnSeen = v;
  readPrinters();
  printerEvents();
  for (TileRt& r : s_tiles) applyPrinterToTile(r);
  printerToast();
}

// Under the photo frame only the printer events run (a new error or the bed
// cooling wakes the deck); the tiles follow once the frame is gone.
uint32_t s_prnWatchSeen = 0;
void printerWatch() {
  const uint32_t v = printersVersion();
  if (v == s_prnWatchSeen) return;
  s_prnWatchSeen = v;
  readPrinters();
  printerEvents();
}

String s_autoFrom;  // the page shown before an "auto" page took over
String s_autoTo;    // an "auto" page that appeared and is not shown yet
uint32_t s_autoQueued = 0;
bool s_autoRotation = false;
constexpr uint32_t AUTO_WAIT_MS = 3000;

bool autoNavPending() { return s_autoTo.length() != 0; }

// The slide to an "auto" page needs its image: wait for it, then jump when it
// is late. Dropped if the user is busy with the screen all that time.
void autoNavTick() {
  if (!s_autoTo.length()) return;
  const uint32_t touch = s_autoRotation ? touchLastActivity() : 0;
  const uint32_t now = millis();
  if (s_autoRotation && now - touch < now - s_autoQueued) {
    s_autoTo = "";
    return;
  }
  const bool late = now - s_autoQueued > AUTO_WAIT_MS;
  if (!canRebuild() || compMode() != COMP_NONE) {
    if (late) s_autoTo = "";
    return;
  }
  const int i = pageIndexOf(s_autoTo);
  if (i >= 0 && i != sh.active && !sh.valid[i] && !late) return;
  if (i >= 0 && i != sh.active) goToPage(s_autoTo);
  s_autoTo = "";
}

// Same slide for a printer error (printerEvents); the "auto" return stays as it was.
void autoNavTo(const String& id, bool rotation) {
  s_autoTo = id;
  s_autoQueued = millis();
  s_autoRotation = rotation;
}

// The opened "button" page goes once the user leaves it, or when the slide to it never came.
// Going back closes the pages after the one shown; leaving the chain closes them all.
void buttonPageTick() {
  if (s_btnChain.empty() || frameLive()) return;
  const String cur = activePageId();
  if (!s_buttonArrived) {
    if (cur == s_btnChain.back()) s_buttonArrived = true;
    else if (millis() - s_buttonMs > AUTO_WAIT_MS + 2000) {
      s_btnChain.pop_back();
      s_chainMoved = true;
    } else return;
  }
  s_buttonArrived = true;
  const auto at = std::find(s_btnChain.begin(), s_btnChain.end(), cur);
  const size_t was = s_btnChain.size();
  if (at == s_btnChain.end()) s_btnChain.clear();
  else s_btnChain.erase(at + 1, s_btnChain.end());
  if (s_btnChain.size() != was) s_chainMoved = true;
}

uint32_t s_homeAfterS = 0;  // NVS "deckui"/"homeS" (1.6.2-beta: "homeMin" in minutes), 0 = off
String s_homeSeen;  // by id: pages coming or going around it move its index
uint32_t s_homeSinceMs = 0;  // last page change: a move by MQTT or a button counts as use too

// "Back to the home page" after the set time without a touch (#16).
void homeTick() {
  if (frameLive()) s_homeSeen = "";  // after the saver page the wait starts again
  if (!s_homeAfterS || frameLive()) return;
  const uint32_t now = millis();
  const String cur = activePageId();
  if (cur != s_homeSeen) {
    s_homeSeen = cur;
    s_homeSinceMs = now;
  }
  if (s_autoTo.length() || !canRebuild() || compMode() != COMP_NONE) return;
  const uint32_t wait = s_homeAfterS * 1000UL;
  if (now - touchLastActivity() < wait || now - s_homeSinceMs < wait) return;
  const int home = homePage();
  s_homeSinceMs = now;  // a slide that does not start is not retried every pass
  const PageDef* def = sh.active < s_count ? s_pages[sh.active].def : nullptr;
  if (def && def->autoShow) return;  // an "auto" page stays while its condition holds
  if (printerFollowHolds(cur)) return;
  if (home != sh.active && home < s_count && s_pages[home].def) goToPage(s_pages[home].def->id);
}

// Cascade moves each page's grid columns; the header above moves as one.
void syncCascade() {
  const int orient = logicalW() > logicalH() ? ORIENT_LANDSCAPE : ORIENT_PORTRAIT;
  uint8_t cols[MAX_PAGES] = {};
  int16_t top[MAX_PAGES] = {};
  uint16_t cuts[MAX_PAGES] = {};
  const int w = logicalW();
  for (int i = 0; i < s_count && i < MAX_PAGES; i++) {
    const Page& pg = s_pages[i];
    cols[i] = pg.grid && pg.def ? pg.def->cols[orient] : 0;
    top[i] = pg.grid ? (int16_t)(lv_obj_get_y(pg.grid) + 4) : 0;
    cuts[i] = cols[i] > 1 ? (uint16_t)(((1u << cols[i]) - 1) & ~1u) : 0;  // edges 1 .. cols-1
  }
  // Same edge formula as the compositor; a tile or frame across one drops that cut.
  auto across = [&](int page, lv_obj_t* o) {
    const int n = cols[page], x1 = lv_obj_get_x(o), x2 = x1 + lv_obj_get_width(o);
    const float cw = (float)(w - 16 - 7 * (n - 1)) / n;
    for (int k = 1; k < n; k++) {
      const int e = 8 + (int)lroundf(k * (cw + 7)) - 4;
      if (x1 < e && e < x2) cuts[page] &= (uint16_t)~(1u << k);
    }
  };
  for (const TileRt& r : s_tiles) {
    if (r.page < 0 || r.page >= MAX_PAGES || cols[r.page] < 2 || r.off) continue;
    across(r.page, r.obj);
  }
  for (const FrameRt& f : s_frames) {
    if (lv_obj_has_flag(f.obj, LV_OBJ_FLAG_HIDDEN)) continue;
    for (int i = 0; i < s_count && i < MAX_PAGES; i++)
      if (s_pages[i].grid == lv_obj_get_parent(f.obj) && cols[i] > 1) across(i, f.obj);
  }
  // No usable cut at all would mean "all" to the compositor: one band then.
  for (int i = 0; i < MAX_PAGES; i++)
    if (cols[i] > 1 && !cuts[i]) cols[i] = 1;
  portENTER_CRITICAL(&s_mux);
  memcpy(sh.gridCols, cols, sizeof(cols));
  memcpy(sh.gridTop, top, sizeof(top));
  memcpy(sh.gridCuts, cuts, sizeof(cuts));
  portEXIT_CRITICAL(&s_mux);
}

int builtIndexOf(const PageDef& pd) {
  for (int i = 0; i < s_built; i++)
    if (s_pages[i].def == &pd) return i;
  return -1;
}

// A page "when" flipped: the built pages take their places again, the shown
// ones in config order and the parked ones behind them. A parked page keeps
// its glass, not its swipe image. False while a gesture has the page images.
bool arrangePages(bool flipWhen) {
  portENTER_CRITICAL(&s_mux);
  const bool taken = sh.owned;
  sh.owned = true;  // no swipe starts while the pages move
  portEXIT_CRITICAL(&s_mux);
  if (taken) return false;
  bandCancel();  // s_band.page is an index the move below changes
  s_chainMoved = false;

  for (PageDef& pd : s_cfg.pages) {
    if (!flipWhen || pd.when.kind == WHEN_ALWAYS || whenWanted(pd) == pd.shown) continue;
    Serial.printf("Deck: page '%s' %s\n", pd.id.c_str(), pd.shown ? "hides" : "shows");
    pd.shown = !pd.shown;
  }
  int from[MAX_PAGES], to[MAX_PAGES], n = 0, shown = 0;
  std::vector<const PageDef*> order;
  for (const PageDef& pd : s_cfg.pages)
    if (pd.shown && builtIndexOf(pd) >= 0) order.push_back(&pd);
  chainOrder(order);
  for (const PageDef* pd : order) from[n++] = builtIndexOf(*pd);
  shown = n;
  for (const PageDef& pd : s_cfg.pages) {
    const int i = builtIndexOf(pd);
    if (i >= 0 && !pd.shown) from[n++] = i;
  }
  const int oldCount = s_count, oldActive = sh.active;
  int active = -1;
  for (int k = 0; k < n; k++) {
    to[from[k]] = k;
    if (k < shown && from[k] == oldActive && oldActive < oldCount) active = k;
  }
  const bool left = active < 0;  // the shown page went (or there was none)
#if BOARD_HAS_ENCODER
  if (left) encoderClearTiles();
#endif

  Page moved[MAX_PAGES];
  bool valid[MAX_PAGES] = {}, was[MAX_PAGES] = {};
  Src src[MAX_PAGES] = {};
  for (int k = 0; k < n; k++) {
    moved[k] = std::move(s_pages[from[k]]);
    was[k] = from[k] < oldCount;
    valid[k] = was[k] && k < shown && sh.valid[from[k]];
    src[k] = sh.src[from[k]];
  }
  for (int k = 0; k < n; k++) s_pages[k] = std::move(moved[k]);
  for (TileRt& r : s_tiles) r.page = to[r.page];
  s_count = shown;
  if (left) active = shown ? homePage() : 0;
  portENTER_CRITICAL(&s_mux);
  memcpy(sh.valid, valid, sizeof(valid));
  memcpy(sh.src, src, sizeof(src));
  portEXIT_CRITICAL(&s_mux);
  setColumns(active);
  setPager(active);

  const int w = logicalW();
  s_prnPagesUp = false;
  for (int k = 0; k < n; k++) {
    Page& p = s_pages[k];
    const bool now = k < shown;
    lv_obj_set_pos(p.root, now && k == active ? 0 : w, 0);
    if (now && printerPage(*p.def)) s_prnPagesUp = true;
    if (now && !was[k]) {
      p.stale = true;  // snapPage gives it a swipe image
    } else if (!now && was[k]) {
      if (p.snap) lv_draw_buf_destroy(p.snap);
      p.snap = nullptr;
    }
  }
  s_zonesDirty = true;
  syncCascade();
  if (left) {
    s_gen++;
    qpMarkPageStale();
    lv_obj_invalidate(lv_screen_active());
  }
  releaseSwipe();
  return true;
}

// A "when" page whose condition flipped comes or goes in place, and so do
// tiles on their page. A page that goes while shown is left first (back where
// an "auto" switch came from).
void whenSync() {
  whenTrack();
  printerFollowTick();
  autoNavTick();
  homeTick();
  buttonPageTick();
  if (!canRebuild() || compMode() != COMP_NONE) return;
  const String cur = activePageId();
  String autoTo, buttonTo;
  bool flip = false;
  for (const PageDef& pd : s_cfg.pages) {
    if (pd.when.kind == WHEN_ALWAYS || whenWanted(pd) == pd.shown) continue;
    if (pd.shown && pd.id == cur) {
      const String other = printerFollowOther(pd.id);
      int back = pageIndexOf(other.length() ? other : s_autoFrom);
      if (back < 0 || back == sh.active) back = homePage();
      if (back == sh.active) back = 0;
      if (back != sh.active) {
        s_autoFrom = "";
        goToPage(s_pages[back].def->id);
        if (!s_frameSync) return;  // moved once the slide is over
      }
    }
    if (!pd.shown && pd.when.kind == WHEN_BUTTON) buttonTo = pd.id;
    else if (!pd.shown && pd.autoShow && !autoTo.length()) autoTo = pd.id;
    flip = true;
  }
  if ((flip || s_chainMoved) && !arrangePages(true)) return;
  for (PageDef& pd : s_cfg.pages) {
    bool moved = false;
    for (TileDef& t : pd.tiles) {
      if (t.when.kind == WHEN_ALWAYS || whenWanted(t) == t.shown) continue;
      Serial.printf("Deck: tile '%s' %s\n", t.id.c_str(), t.shown ? "hides" : "shows");
      t.shown = !t.shown;
      moved = true;
    }
    const int page = moved ? builtIndexOf(pd) : -1;
    if (page >= 0) placePage(page);
  }
  if (autoTo.length()) {
    s_autoFrom = cur;
    autoNavTo(autoTo);
  }
  if (buttonTo.length()) autoNavTo(buttonTo);
}

// Frame wake: what deckTick skipped while asleep runs under the picture, so
// the page that flies back in is current. page: the one to wake to, "" = stay.
void frameJumpTo(const String& id) {
  s_frameSync = true;
  goToPage(id);
  s_frameSync = false;
}

// The sleep page may be a parked "button" page: it joins the chain from the page
// in use and goes again once the deck wakes elsewhere (buttonPageTick).
bool frameOpenPage(const String& id) {
  for (PageDef& pd : s_cfg.pages) {
    if (pd.id != id || pd.when.kind != WHEN_BUTTON || pd.shown || builtIndexOf(pd) < 0) continue;
    frameJumpTo(id);  // only opens the chain: the page is not shown yet
    pd.shown = true;
    if (!arrangePages(false)) {
      pd.shown = false;
      s_btnChain.pop_back();
      return false;
    }
    s_buttonArrived = true;  // a wake on another page closes it at once
    return pageIndexOf(id) >= 0;
  }
  return false;
}

void frameCatchUp(const String& page) {
  s_frameSync = true;
  if (page.length()) goToPage(page);
  updateHeaders();
  haSync();
  httpSync();
  printerSync();
  whenSync();
  pcSync(false);
  mediaArtTick();
  playerTick();
  s_frameSync = false;
}

// Bench timing for GET /api/deck/perf.
enum PerfPart { PP_WEB, PP_PC, PP_OTHER, PP_WHEN, PP_PCSYNC, PP_MEDIA, PP_ANIM, PP_LV, PP_SNAP, PP_N };
const char* const PERF_COLS = "ms,web,pc,other,when,pcsync,media,anim,lv,snap";
struct PerfRow {
  uint32_t ms;
  uint32_t us[PP_N];
};
constexpr int PERF_ROWS = 256;
PerfRow* s_perfRows = nullptr;  // PSRAM ring, allocated by the first read
int s_perfHead = 0, s_perfCount = 0;
uint32_t s_perfLost = 0, s_perfMinUs = 25000, s_perfPasses = 0, s_perfPassMax = 0;
PanelStats s_perfPanel = {};

// Every panelTakeStats goes through here, so the serial log and the bench share the counters.
PanelStats takePanelStats() {
  const PanelStats p = panelTakeStats();
  s_perfPanel.frames += p.frames;
  s_perfPanel.compFrames += p.compFrames;
  s_perfPanel.teLate += p.teLate;
  s_perfPanel.teTimeouts += p.teTimeouts;
  s_perfPanel.lvDropped += p.lvDropped;
  s_perfPanel.flushUsMax = std::max(s_perfPanel.flushUsMax, p.flushUsMax);
  s_perfPanel.frameUsMax = std::max(s_perfPanel.frameUsMax, p.frameUsMax);
  s_perfPanel.buildUsAvg = std::max(s_perfPanel.buildUsAvg, p.buildUsAvg);
  s_perfPanel.gapMaxUs = std::max(s_perfPanel.gapMaxUs, p.gapMaxUs);
  s_perfPanel.overlayOnlyFrames += p.overlayOnlyFrames;
  s_perfPanel.overlayFrames += p.overlayFrames;
  s_perfPanel.popupRefreshCount += p.popupRefreshCount;
  s_perfPanel.popupRefreshUsTotal += p.popupRefreshUsTotal;
  s_perfPanel.popupRefreshUsMax = std::max(s_perfPanel.popupRefreshUsMax, p.popupRefreshUsMax);
  s_perfPanel.lvWritableWaitCount += p.lvWritableWaitCount;
  s_perfPanel.lvWritableWaitUsTotal += p.lvWritableWaitUsTotal;
  s_perfPanel.lvWritableWaitUsMax = std::max(s_perfPanel.lvWritableWaitUsMax, p.lvWritableWaitUsMax);
  return p;
}

void perfPass(const uint32_t (&us)[PP_N]) {
  uint32_t total = 0;
  for (uint32_t u : us) total += u;
  s_perfPasses++;
  s_perfPassMax = std::max(s_perfPassMax, total);
  if (!s_perfRows || total < s_perfMinUs) return;
  if (s_perfCount == PERF_ROWS) s_perfLost++;
  else s_perfCount++;
  PerfRow& r = s_perfRows[s_perfHead];
  s_perfHead = (s_perfHead + 1) % PERF_ROWS;
  r.ms = millis();
  memcpy(r.us, us, sizeof(r.us));
}

void logStats() {
  const uint32_t now = millis();
  if (now - s_lastStats < STATS_MS) return;
  s_lastStats = now;
  const PanelStats p = takePanelStats();
  if (!p.frames && !s_waitTimeouts) return;
  Serial.printf("Deck: frames=%u comp=%u flush=%u/%uus build=%uus te_late=%u te_to=%u "
                "lv_drop=%u gap_max=%uus wait_to=%u snap_max=%uus int_free=%u\n",
                (unsigned)p.frames, (unsigned)p.compFrames, (unsigned)p.flushUsAvg,
                (unsigned)p.flushUsMax, (unsigned)p.buildUsAvg, (unsigned)p.teLate,
                (unsigned)p.teTimeouts, (unsigned)p.lvDropped, (unsigned)p.gapMaxUs,
                (unsigned)s_waitTimeouts, (unsigned)s_snapUsMax,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  s_waitTimeouts = 0;
  s_snapUsMax = 0;
}

}  // namespace deckui

using namespace deckui;

// --- Public API ----------------------------------------------------------------------
bool deckBegin(uint8_t rotation) {
  if (!panelBegin(rotation)) return false;

  String source, err;
  deckConfigLoad(s_cfg, &source, &err);
  Serial.printf("Deck: config from %s, %u pages\n", source.c_str(), (unsigned)s_cfg.pages.size());
  wxSync();

  lv_init();
  lv_tick_set_cb(tickCb);
  s_disp = lv_display_create(logicalW(), logicalH());
  lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(s_disp, panelLvBuffer(0), panelLvBuffer(1), FRAME_BYTES,
                         LV_DISPLAY_RENDER_MODE_DIRECT);
  lv_display_set_flush_cb(s_disp, flushCb);
  lv_display_set_flush_wait_cb(s_disp, flushWaitCb);
  lv_display_add_event_cb(s_disp, lvWriteCb, LV_EVENT_REFR_START, nullptr);
  lv_display_add_event_cb(s_disp, lvWriteCb, LV_EVENT_REFR_READY, nullptr);

  // Timers run newest first: recreate animation before adding input,
  // so each pass reads input, advances animations, then draws.
  lv_anim_enable_vsync_mode(true);
  lv_anim_enable_vsync_mode(false);
  // The tick moves once per TE edge, by 16 or 17 ms: a shorter period fires on every step.
  lv_timer_set_period(lv_anim_get_timer(), 10);
  lv_timer_set_period(lv_display_get_refr_timer(s_disp), 10);

  s_indev = lv_indev_create();
  lv_indev_set_type(s_indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(s_indev, indevRead);
  lv_indev_set_long_press_time(s_indev, 450);

  static const lv_style_prop_t kPressProps[] = {
    LV_STYLE_TRANSFORM_WIDTH, LV_STYLE_TRANSFORM_HEIGHT, LV_STYLE_BG_COLOR, LV_STYLE_PROP_INV};
  lv_style_transition_dsc_init(&s_pressTrans, kPressProps, lv_anim_path_ease_out, 90, 0, nullptr);

  setPalette(dispSettings.theme);
  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
  lv_obj_set_style_text_font(scr, &deck_font_14, 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(scr, LV_SCROLLBAR_MODE_OFF);

  if (!iconsLoad(iconsPath(), err)) Serial.printf("Deck: icons: %s\n", err.c_str());
  LittleFS.remove(String(tweenPath()) + ".up");  // an upload cut off by a power loss
  LittleFS.remove("/statecons.pack");            // the pack's name and format before release
  if (LittleFS.exists(tweenPath())) {
    if (TweenPack* pack = tweenRead(tweenPath(), false, err)) tweenUse(pack);
    else Serial.printf("Deck: Tweenicons: %s\n", err.c_str());
  }
  if (wallOnSd() && !brandLoad(err)) Serial.printf("Deck: brand icons: %s\n", err.c_str());
  {
    Preferences prefs;
    if (prefs.begin("deckui", true)) {
      s_header = prefs.getBool("hdr", true);
      s_pageDots = prefs.getBool("dots", true);
      s_cardIds = prefs.getBool("cardIds", true);
      s_pageSwipe = prefs.getBool("swipe", true);
      const uint8_t qp = prefs.getUChar("qp", QP_OPEN);
      s_qpMode = qp <= QP_OFF ? (QuickPanelMode)qp : QP_OPEN;
      s_homeAfterS = prefs.isKey("homeS") ? prefs.getULong("homeS", 0) : prefs.getUChar("homeMin", 0) * 60UL;
      if (!deckHomeAfterValid(s_homeAfterS)) s_homeAfterS = 0;
      const uint8_t look = prefs.getUChar("ntfLook", NOTIFY_BANNER);
      s_notifyLook = look <= NOTIFY_FULL ? look : NOTIFY_BANNER;
      langSet(prefs.getString("lang", "en").c_str());
      prefs.end();
    }
  }
  haBegin();
  for (const PageDef& pd : s_cfg.pages)
    if (pd.home && !s_keepPage.length()) s_keepPage = pd.id;  // boot on it (first page while hidden)
  buildPages();
  touchBegin();
  Serial.printf("Deck: LVGL %d.%d.%d up, %d pages, %dx%d\n", LVGL_VERSION_MAJOR,
                LVGL_VERSION_MINOR, LVGL_VERSION_PATCH, s_count, logicalW(), logicalH());
  return true;
}

namespace deckui {

bool s_animDue = false, s_animPainted = false, s_animFastDue = false;
uint32_t s_animMs = 0;
int64_t s_animAtUs = 0, s_animFastAtUs = 0;
static int64_t s_animDrawnUs = 0;      // last frame drawn for the animation clock
constexpr int64_t ANIM_DRIVE_US = 60000;  // longer than two 30 fps steps apart

// animDue every second refresh, animFastDue every refresh, timed for the
// refresh the frame reaches the glass on, so steps match what the eye sees.
// Without a panel clock both are 30 fps on millis().
void animClockTick() {
  s_animDue = s_animFastDue = false;
  int64_t period = 0;
  const int64_t at = panelAnimTargetUs(esp_timer_get_time(), &period);
  if (!at) {
    // Steps on a fixed grid, so loop jitter does not stretch the frame period.
    static uint32_t grid = 0;
    const uint32_t ms = millis();
    if (ms - grid < SPARK_FRAME_MS) return;
    grid = ms - grid < 2 * SPARK_FRAME_MS ? grid + SPARK_FRAME_MS : ms;
    if ((int32_t)(ms - s_animMs) > 0) s_animMs = ms;  // never back from a refresh time
    s_animDue = s_animFastDue = true;
    return;
  }
  if (at - s_animFastAtUs < period / 2) return;
  s_animFastAtUs = at;
  s_animMs = (uint32_t)(at / 1000);
  s_animFastDue = true;
  if (at - s_animAtUs < 2 * period - period / 2) return;
  s_animAtUs = at;
  s_animDue = true;
}

// The screen is lit and nothing covers the shown page: its tiles may animate.
bool tilesShowing() {
  return !manualDisplayOff() && currentBacklightLevel() && !s_qp.open && !s_modalCard && !s_ed.root;
}

// The shown page's PC charts glide on the animation clock.
uint32_t s_sparkMs = 0;

bool sparkGliding() { return dispSettings.smoothCharts && tilesShowing(); }

void sparkTick() {
  if (!(advSettings.charts60 ? s_animFastDue : s_animDue)) return;
  const uint32_t now = s_animMs;
  const uint32_t dt = now - s_sparkMs;
  s_sparkMs = now;
  if (!sparkGliding()) return;
  for (TileRt& r : s_tiles)
    if (r.spark && r.page == sh.active && !r.off && sparkRender(r, now, true, std::min<uint32_t>(dt, 200))) {
      s_sparkPaintMs = millis();
      s_animPainted = true;
    }
}

}  // namespace deckui

void deckTick() {
  if (!s_disp) return;

  int8_t landing;
  if (compTakeLanding(&landing)) {
    if (landing) {
      switch (sh.gesture) {
        case Shared::GEST_PAGE: switchTo(sh.target); break;
        case Shared::GEST_PANEL_OPEN: showPanel(true); break;
        case Shared::GEST_PANEL_CLOSE: showPanel(false); break;
      }
      compSetHoldGen(s_gen);
    }
    releaseSwipe();
  }
  // A swipe took the touch (indevRead drops LVGL's press).
  if (touchTakeSwipeStarted()) fxCancelRipples();
  panelSetPageFx(fxPage());
  s_pageTiles = fxPageTiles();
  syncCascade();

  if (touchTakeActivity() && (displaySleepingForTouch() || frameActive() || frameLive())) {
    wakeDisplayFromTouch();
    touchSuppressUntilRelease();
  }
#if BOARD_HAS_ENCODER
  encoderTick();
#endif
  presenceTick();
  frameTick();
  deck::tilesSwipeTick();

  // System screens (splash, WiFi setup, OTA) cover the pages: no gestures,
  // no panel or card under them.
  const ScreenState sc = getScreenState();
  const bool systemScreen = sc != SCREEN_DECK;
  if (systemScreen && (sh.swipeEnabled || s_qp.open || s_modalCard || s_ed.root)) {
    compCancel();
    releaseSwipe();
    hidePanelNow();
    closeModal();
    edClose();
  }
  portENTER_CRITICAL(&s_mux);
  sh.swipeEnabled = !systemScreen && !frameActive() && !frameLive();
  portEXIT_CRITICAL(&s_mux);
  sysScreenSync(sc);
  // Once per boot, when the deck is first visible.
  static bool sdWarned = false;
  if (!sdWarned && !systemScreen && currentBacklightLevel() && !compOwnsScreen() && wallSdError()[0]) {
    sdWarned = true;
    deckToastShow(tx(L_T_SD_FAILED), 6000);
  }

  clockTimerTick(systemScreen);
  if (compOwnsScreen()) return;  // LVGL stays frozen during a drag or slide

  mqttTick();
  if (compOwnsScreen()) return;

  if (frameActive()) {
    pinTick();  // the frame locks the PIN; the wake touch must not find it still open
    if (notifyBannerShown()) notifyTeardown();  // shown again once the frame ends
    printerWatch();
    frameTick();
    if (!compOwnsScreen()) {
      if (frameIdle()) tickWallpaper(true);
      dailyBarSync();
      lv_timer_handler();
    }
    return;
  }

  uint32_t us[PP_N] = {deckPerfWebUs, deckPerfPcUs};
  uint32_t t = micros();
  s_passT0 = t;
  const auto lap = [&](PerfPart p) {
    const uint32_t n = micros();
    us[p] += n - t;
    t = n;
  };
  if (s_ed.pending != EditState::P_NONE) edFinish();
  tickWallpaper(false);
  dailyBarSync();
  updateHeaders();
  blinkClocks();
  qpUpdateStatus(false);
  qpCheckLayout();
  haSync();
  httpSync();
  printerSync();
  lap(PP_OTHER);
  whenSync();
  lap(PP_WHEN);
  pcCmdSync();
  pairSync();
  pinTick();
  notifyTick();
  pcSync(false);
  lap(PP_PCSYNC);
  mediaArtTick();
  playerTick();
  cameraTick();
  photoTick();
  pcVolumeTick();
  static bool frameWx = false;
  if (frameWx != wxFrameWanted()) {
    frameWx = !frameWx;
    wxSync();
  }
  weatherTick();
  lap(PP_MEDIA);
  s_animDrewPass = false;
  if (!systemScreen) {
    animClockTick();
    sparkTick();
    heroTick();
    vizTick();
    wxTick();
    animTick();
    attentionTick();
    liveTick();
    clockFxTick();
    agentTileSync();
#if BOARD_HAS_ENCODER
    encoderAnimTick();
#endif
  }
  // Draw the animation frame now, not at LVGL's next refresh. While such frames come,
  // LVGL's own animations ride in them: its tick has another phase, and a second frame
  // per refresh halves the frame rate of both.
  bool drive = false;
  if (!systemScreen) {
    const int64_t now = esp_timer_get_time();
    if (s_animPainted) s_animDrawnUs = now;
    drive = s_animDrawnUs && now - s_animDrawnUs < ANIM_DRIVE_US;
  }
  // Between 30 fps steps only when LVGL has something to move or draw (an invalid area
  // resumes its refresh timer).
  const auto lvWants = [] {
    return lv_anim_count_running() || !lv_timer_get_paused(lv_display_get_refr_timer(s_disp));
  };
  if (s_animPainted || (drive && s_animFastDue && lvWants())) {
    if (s_animPainted) s_animDrewPass = s_animDue;
    s_animPainted = false;
    panelLvShowAt(s_animFastAtUs);
    lv_refr_now(nullptr);
  }
  if (drive) {
    lv_timer_reset(lv_anim_get_timer());
    lv_timer_reset(lv_display_get_refr_timer(s_disp));
  }
  syncSwipeZones();
  lap(PP_ANIM);
  lv_timer_handler();
  // Direct paint that no LVGL frame took along: post the last frame again with those rects.
  // At most one frame out before it, so with the next LVGL frame three stay within the token
  // semaphore (a lost token stalls flushWaitCb for 250 ms). Else retry next pass.
  while (s_directPending && s_lvOut > 1 && panelWaitLvReady(0)) s_lvOut--;
  if (s_directPending && s_lvLastIdx >= 0 && s_lvOut <= 1) {
    s_directPending = false;
    panelLvShowAt(s_animFastAtUs);
    s_lvOut++;
    panelPostLv(s_lvLastIdx, s_gen);
  }
  lap(PP_LV);
  if (!systemScreen) refreshOneSnapshot();
  lap(PP_SNAP);
  logStats();
  perfPass(us);
}

uint32_t deckPerfWebUs = 0, deckPerfPcUs = 0;

void deckPerfJson(String& out, uint32_t minUs) {
  static uint32_t t0 = millis(), viz0 = vizSerial();
  takePanelStats();
  const PanelStats& p = s_perfPanel;
  const uint32_t ms = millis() - t0;
  char b[720];
  snprintf(b, sizeof(b),
           "{\"ms\":%u,\"frames\":%u,\"fps\":%.1f,\"comp\":%u,\"teLate\":%u,\"teTimeouts\":%u,\"lvDrop\":%u,"
           "\"flushUsMax\":%u,\"gapMaxUs\":%u,\"passes\":%u,\"passUsMax\":%u,\"vizPackets\":%u,\"vizPeak\":%u,"
           "\"frameUsMax\":%u,\"buildUsAvgMax\":%u,\"overlayOnlyFrames\":%u,\"overlayFrames\":%u,"
           "\"popupRefreshCount\":%u,\"popupRefreshUsTotal\":%u,\"popupRefreshUsMax\":%u,"
           "\"lvWritableWaitCount\":%u,\"lvWritableWaitUsTotal\":%u,\"lvWritableWaitUsMax\":%u,"
           "\"sound\":%s,\"minUs\":%u,\"lost\":%u,\"cols\":\"%s\",\"rows\":[",
           (unsigned)ms, (unsigned)p.frames, ms ? p.frames * 1000.0f / ms : 0.0f, (unsigned)p.compFrames,
           (unsigned)p.teLate, (unsigned)p.teTimeouts, (unsigned)p.lvDropped, (unsigned)p.flushUsMax,
           (unsigned)p.gapMaxUs, (unsigned)s_perfPasses, (unsigned)s_perfPassMax, (unsigned)(vizSerial() - viz0),
           (unsigned)vizPeak(), (unsigned)p.frameUsMax, (unsigned)p.buildUsAvg, (unsigned)p.overlayOnlyFrames, (unsigned)p.overlayFrames,
           (unsigned)p.popupRefreshCount, (unsigned)p.popupRefreshUsTotal, (unsigned)p.popupRefreshUsMax,
           (unsigned)p.lvWritableWaitCount, (unsigned)p.lvWritableWaitUsTotal, (unsigned)p.lvWritableWaitUsMax,
           vizSoundOn() ? "true" : "false", (unsigned)s_perfMinUs, (unsigned)s_perfLost,
           PERF_COLS);
  out = b;
  out.reserve(out.length() + s_perfCount * 64 + 4);
  for (int i = 0; i < s_perfCount; i++) {
    const PerfRow& r = s_perfRows[(s_perfHead - s_perfCount + i + PERF_ROWS) % PERF_ROWS];
    out += i ? ",[" : "[";
    out += r.ms;
    for (uint32_t u : r.us) {
      out += ',';
      out += u;
    }
    out += ']';
  }
  out += "]}";
  if (!s_perfRows) s_perfRows = (PerfRow*)heap_caps_malloc(PERF_ROWS * sizeof(PerfRow), MALLOC_CAP_SPIRAM);
  s_perfHead = s_perfCount = 0;
  s_perfLost = s_perfPasses = s_perfPassMax = 0;
  s_perfMinUs = minUs;
  s_perfPanel = {};
  t0 = millis();
  viz0 = vizSerial();
}

bool deckRefreshClock() {
  int64_t period = 0;
  return panelAnimTargetUs(esp_timer_get_time(), &period) != 0;
}

void deckToast(const char* text) {
  if (s_disp) deckToastShow(text, 1800);
}

void deckRefreshNow() {
  if (!s_disp || compOwnsScreen()) return;
  lv_timer_handler();
  lv_refr_now(s_disp);  // the refresh timer may not be due
}

void deckApplyRotation(uint8_t rotation) {
  wallInvalidateJobs();
  if (!s_disp) return;
  rotation &= 3;
  if (rotation == panelRotation()) return;
  stopGestures();
  destroyPages();
  // set_buffers restarts LVGL on buffer 0: no frame of ours may be in flight.
  while (s_lvOut > 0 && panelWaitLvReady(250)) s_lvOut--;
  s_lvOut = 0;
  s_lvLastIdx = -1;
  s_directPending = false;
  panelSetRotation(rotation);
  lv_display_set_resolution(s_disp, logicalW(), logicalH());
  lv_display_set_buffers(s_disp, panelLvBuffer(0), panelLvBuffer(1), FRAME_BYTES,
                         LV_DISPLAY_RENDER_MODE_DIRECT);
  buildPages();
  sysScreenRelayout();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
}

void deckApplyTheme(uint8_t theme) {
  wallInvalidateJobs();
  if (!s_disp || theme == s_theme) return;
  stopGestures();
  destroyPages();
  setPalette(theme);
  lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(C_BG), 0);
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
}

void deckReloadWallpaper(bool fileChanged) {
  wallInvalidateJobs();
  if (!s_disp || s_theme != THEME_GLASS) return;
  stopGestures();
  destroyPages();
  if (fileChanged) wallFree();  // else wallLoad re-blurs only when blur or dimming changed
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
}

bool deckBenchRender(int n, uint32_t& avgUs, uint32_t& maxUs) {
  if (frameActive()) return false;
  if (!s_disp || !s_count) return false;
  const int a = sh.active;
  Page& pg = s_pages[a];
  if (!pg.snap) return false;
  portENTER_CRITICAL(&s_mux);
  const bool owned = sh.owned;
  if (!owned) {
    sh.busy[a] = true;
    sh.valid[a] = false;
  }
  portEXIT_CRITICAL(&s_mux);
  if (owned) return false;
  lv_obj_update_layout(pg.root);
  uint64_t sum = 0;
  maxUs = 0;
  n = constrain(n, 1, 20);
  for (int i = 0; i < n; i++) {
    const uint32_t t0 = micros();
    lv_snapshot_reshape_draw_buf(pg.root, pg.snap);
    lv_snapshot_take_to_draw_buf(pg.root, LV_COLOR_FORMAT_RGB565, pg.snap);
    const uint32_t dt = micros() - t0;
    sum += dt;
    if (dt > maxUs) maxUs = dt;
  }
  avgUs = (uint32_t)(sum / n);
  portENTER_CRITICAL(&s_mux);
  sh.busy[a] = false;
  portEXIT_CRITICAL(&s_mux);
  pg.stale = true;
  return true;
}

void deckCameraMakeRoom() { cameraMakeRoom(); }

bool deckApplyConfig(const String& text, String& err) {
  if (!s_disp) {
    err = "display not running";
    return false;
  }
  cameraMakeRoom();  // on the S3 a live card leaves too little for a second config
  DeckConfig next;
  if (!deckConfigStore(text, next, err)) return false;
  clockStyleDrop();
  // Tiles point into s_cfg: tear the pages down before replacing it.
  stopGestures();
  s_keepPage = activePageId();  // pages may come, go or move (an opened button page)
  destroyPages(true);
  if (next.largeIcon != s_cfg.largeIcon) iconFontsClose();  // else every size tried keeps a font slot
  s_cfg = next;
  wxSync();
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
  Serial.printf("Deck: new config applied, %u pages\n", (unsigned)s_cfg.pages.size());
  return true;
}

void deckHostnameChanged() {
  if (!s_disp) return;
  DeckConfig next;
  String source;
  if (!deckConfigLoad(next, &source, nullptr) || source != "built-in") return;
  stopGestures();
  destroyPages(true);
  if (next.largeIcon != s_cfg.largeIcon) iconFontsClose();  // else every size tried keeps a font slot
  s_cfg = next;
  wxSync();
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
}

String deckLedEntity() { return s_cfg.ledEntity; }

bool deckSetLedEntity(const String& id, String& err) {
  if (id == s_cfg.ledEntity) return true;
  clockStyleFlush();
  String text;
  deckConfigText(text);
  JsonDocument doc(psramJson());
  if (deserializeJson(doc, text)) {
    err = "stored deck.json is not valid JSON";
    return false;
  }
  if (id.length()) doc["led"]["entity"] = id;
  else doc.remove("led");
  text = "";
  serializeJson(doc, text);
  return deckApplyConfig(text, err);
}

namespace deckui {
void setHeader(bool on) {
  if (on == s_header) return;
  if (frameActive()) stopGestures();
  s_header = on;
  Preferences prefs;
  if (prefs.begin("deckui", false)) {
    prefs.putBool("hdr", on);
    prefs.end();
  }
  for (int i = 0; i < s_built; i++) layoutHeader(s_pages[i]);
  if (s_qp.headerBtn) {
    if (on) lv_obj_add_state(s_qp.headerBtn, LV_STATE_CHECKED);
    else lv_obj_remove_state(s_qp.headerBtn, LV_STATE_CHECKED);
    qpMarkPageStale();
  }
}
}  // namespace deckui

void deckSetHeader(bool on) {
  if (s_disp) setHeader(on);
}

bool deckHeaderVisible() { return s_header; }

void deckSetCardIds(bool on) {
  if (on == s_cardIds) return;
  s_cardIds = on;
  Preferences prefs;
  if (prefs.begin("deckui", false)) {
    prefs.putBool("cardIds", on);
    prefs.end();
  }
}

bool deckCardIdsVisible() { return s_cardIds; }

void deckSetPageSwipe(bool on) {
  if (on == s_pageSwipe) return;
  s_pageSwipe = on;
  Preferences prefs;
  if (prefs.begin("deckui", false)) {
    prefs.putBool("swipe", on);
    prefs.end();
  }
}

bool deckPageSwipe() { return s_pageSwipe; }

void deckSetPageDots(bool on) {
  if (!s_disp || on == s_pageDots) return;
  s_pageDots = on;
  Preferences prefs;
  if (prefs.begin("deckui", false)) {
    prefs.putBool("dots", on);
    prefs.end();
  }
  if (s_count && !s_ed.root) setPager(sh.active);  // the editor shows none
}

bool deckPageDotsVisible() { return s_pageDots; }

void deckSetQuickPanel(QuickPanelMode mode) {
  if (!s_disp || mode > QP_OFF || mode == s_qpMode) return;
  s_qpMode = mode;
  Preferences prefs;
  if (prefs.begin("deckui", false)) {
    prefs.putUChar("qp", mode);
    prefs.end();
  }
  pinTick();  // closes an open panel that is locked now
}

QuickPanelMode deckQuickPanel() { return s_qpMode; }

bool deckHomeAfterValid(uint32_t seconds) { return seconds == 0 || (seconds >= 10 && seconds <= 86400); }

void deckSetHomeAfter(uint32_t seconds) {
  if (!s_disp || !deckHomeAfterValid(seconds) || seconds == s_homeAfterS) return;
  s_homeAfterS = seconds;
  Preferences prefs;
  if (prefs.begin("deckui", false)) {
    if (prefs.putULong("homeS", seconds) == sizeof(uint32_t)) prefs.remove("homeMin");
    prefs.end();
  }
}

uint32_t deckHomeAfter() { return s_homeAfterS; }

void deckSetLanguage(const char* code) {
  if (!s_disp || !code || !strcmp(code, langCode()) || !langSet(code)) return;
  Preferences prefs;
  if (prefs.begin("deckui", false)) {
    prefs.putString("lang", code);
    prefs.end();
  }
  stopGestures();
  destroyPages(true);
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
}

bool deckInstallIcons(const char* uploaded, String& err) {
  if (!s_disp) {
    err = "display not running";
    return false;
  }
  // The pages hold the current fonts: tear them down before the swap.
  stopGestures();
  destroyPages();
  const bool ok = iconsLoad(uploaded, err);
  if (ok) {
    LittleFS.remove(iconsPath());
    if (!LittleFS.rename(uploaded, iconsPath())) err = "font loaded but not stored";
  } else {
    LittleFS.remove(uploaded);
  }
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
  return ok && !err.length();
}

bool deckInstallTween(const char* uploaded, String& err) {
  TweenPack* pack = nullptr;
  if (!s_disp) err = "display not running";
  else if (s_ed.root) err = "finish editing the page on the device first";
  else pack = tweenRead(uploaded, true, err);
  // Renamed over the old pack: a failure leaves that one, on flash and on screen.
  if (pack && !LittleFS.rename(uploaded, tweenPath())) {
    err = "could not store the pack";
    tweenDrop(pack);
    pack = nullptr;
  }
  if (!pack) {
    LittleFS.remove(uploaded);
    return false;
  }
  // Tile players point into the pack in use.
  stopGestures();
  destroyPages(true);
  tweenUse(pack);
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
  return true;
}

bool deckDropTween() {
  if (!s_disp || s_ed.root || !LittleFS.remove(tweenPath())) return false;
  stopGestures();
  destroyPages();
  tweenUse(nullptr);
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
  return true;
}

void deckReleaseIcons() {
  if (!s_disp) {
    iconsUnload();
    return;
  }
  stopGestures();
  destroyPages();
  iconsUnload();
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
}

bool deckInstallBrand(const char* font, const char* names, String& err) {
  if (!s_disp) { err = "display not running"; return false; }
  stopGestures();
  destroyPages();
  const bool ok = brandInstall(font, names, err);
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
  return ok;
}

bool deckRemoveBrand(String& err) {
  if (!s_disp) return brandRemove(err);
  stopGestures();
  destroyPages();
  const bool ok = brandRemove(err);
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
  return ok;
}

bool deckFreeFarPageImage() { return freeFarImage(true, -1); }

String deckPrintersJson() {
  JsonDocument doc;
  JsonArray arr = doc["printers"].to<JsonArray>();
  doc["stack_free"] = printersStackFree();
  PrinterState* s = (PrinterState*)heap_caps_malloc(sizeof(PrinterState), MALLOC_CAP_SPIRAM);
  if (s) new (s) PrinterState();
  for (const PrinterDef& d : s_cfg.printers) {
    JsonObject o = arr.add<JsonObject>();
    o["id"] = d.id;
    o["secret"] = printerHasSecret(d.id);
    o["source"] = d.ha ? "ha" : "lan";
    o["powered"] = printerPowered(d.id);
    if (!s || !printerRead(d.id, *s)) continue;
    static const char* const kLink[] = {"off", "connecting", "online", "failed", "absent"};
    o["link"] = kLink[s->link < 5 ? s->link : 0];
    o["err"] = s->err;
    o["state"] = s->gcodeState;
    o["progress"] = s->progress;
    o["dual"] = s->dualNozzle;
    o["chamber"] = isfinite(s->chamber);
    o["ams"] = s->amsCount;
    JsonArray slots = o["slots"].to<JsonArray>();  // per unit, for the printer page template
    for (int u = 0; u < s->amsCount && u < PRN_AMS_UNITS; u++) slots.add(s->ams[u].slots);
  }
  heap_caps_free(s);
  String out;
  serializeJson(doc, out);
  return out;
}

void deckPrintersReapply() { printersApply(s_cfg); }

void deckSetPrinters(bool on) {
  if (on == advSettings.printers) return;
  advSettings.printers = on;
  printersApply(s_cfg);  // before the rebuild: a printer page shows only while powered
  if (!s_disp) return;
  stopGestures();
  destroyPages(true);
  buildPages();
  s_gen++;
  lv_obj_invalidate(lv_screen_active());
}

bool deckTestCard(const String& tileId, bool player) {
  if (frameActive()) return false;
  if (s_ed.root) return false;  // the editor blocks gestures until it closes
  for (size_t i = 0; i < s_tiles.size(); i++) {
    if (s_tiles[i].def->id != tileId || s_tiles[i].off) continue;
    if (s_tiles[i].def->type == TILE_PRINTER) return false;  // touch never opens a card there
    if (s_tiles[i].def->type == TILE_CLOCK) openClockCard((int)i);
    else if (player && s_tiles[i].mediaHa) openPlayerCard(s_tiles[i], false);
    else if (player) return false;
    else openModal((int)i);
    return true;
  }
  return false;
}

bool deckTestTap(const String& tileId, bool hold) {
  if (frameActive()) return false;
  if (s_ed.root) return false;
  for (TileRt& r : s_tiles) {
    if (r.def->id != tileId || r.off || r.def->type == TILE_METRIC || r.def->type == TILE_CLOCK ||
        r.def->type == TILE_MEDIA || r.def->type == TILE_VIZ || r.def->type == TILE_WEATHER) continue;
    const TileAction& a = hold ? r.def->hold : r.def->tap;
    if (a.kind == ACT_PC) return false;  // PC commands require a real touch.
    requestAction(r, hold);
    return true;
  }
  return false;
}

bool deckTestPreset(const String& tileId, int preset) {
  if (frameActive() || s_ed.root) return false;
  for (TileRt& r : s_tiles)
    if (r.def->id == tileId && !r.off && hasPresets(*r.def)) return presetPress(*r.def, preset);
  return false;
}

bool deckTestSlide(const String& tileId, int pct) {
  if (frameActive()) return false;
  for (TileRt& r : s_tiles) {
    if (r.def->id != tileId || !r.fill || r.off) continue;
    if (r.def->pcVolume) return false;  // PC commands require a real touch.
    const float f = constrain(pct, 0, 100) / 100.0f;
    return setWish(r.def->entity, true, f);
  }
  return false;
}

bool deckTestConfirm(bool ok) {
  if (s_confirmHold < 0 || s_modalTile < 0 || (size_t)s_modalTile >= s_tiles.size()) return false;
  const TileDef& d = *s_tiles[s_modalTile].def;
  const TileAction& a = s_confirmHold ? d.hold : d.tap;
  if (a.kind == ACT_PC) return false;  // PC commands require a real touch.
  if (ok) onConfirmOk(nullptr);
  else closeModal();
  return true;
}

bool deckTestPin(const String& keys) { return deckTestPinKeys(keys); }

bool deckTestEdit(const String& op, int tile, int x, int y, int w, int h) {
  if (frameActive()) return false;
  if (!s_disp) return false;
  if (op == "open") {
    edOpen(sh.active);
    return s_ed.root != nullptr;
  }
  if (op == "touch") {  // as a finger would: asks for the PIN when the screen is locked
    editGuard([]() { edOpen(sh.active); });
    return true;
  }
  if (!s_ed.root) return false;
  if (op == "done" || op == "cancel") {
    s_ed.pending = op == "done" ? EditState::P_SAVE : EditState::P_CANCEL;
    return true;
  }
  // Picker: pick = open it on group `tile`, pickrow = add row `tile`, pickclose.
  if (op == "pick") {
    if (s_pick) pickFill(tile, x > 0 ? x : 0);  // x = first row, for paging
    else pickOpen(tile);
    return s_pick != nullptr;
  }
  if (op == "pickrow") {
    if (!s_pick || tile < 0 || tile >= (int)s_pickRows.size()) return false;
    const bool ok = edAdd(s_pickRows[tile].id, s_pickRows[tile].name);
    if (ok) pickClose();
    return ok;
  }
  if (op == "pickclose") {
    pickClose();
    return true;
  }
  if (tile < 0 || tile >= (int)s_ed.tiles.size() || !s_ed.tiles[tile].box || s_ed.tiles[tile].removed)
    return false;
  if (op == "remove") {
    edRemove(tile);
    return true;
  }
  if (op != "move") return false;
  const Cell& cur = s_ed.tiles[tile].c;
  const Cell c = {true, x, y, w > 0 ? w : cur.w, h > 0 ? h : cur.h};
  const bool resize = c.w != cur.w || c.h != cur.h;
  if (!edApply(tile, c, resize)) return false;
  edLayout();
  return true;
}

static struct {
  lv_timer_t* timer = nullptr;
  String page, to;      // ids; to: the page it turned to
  int tile = -1;        // in s_tiles, which only a rebuild changes: that ends the demo
  bool onOff = false;   // the tile has no state of its own to disturb
  int step = 0, dir = 0, tries = 0;
  uint32_t touch = 0;
} s_demo;

// Also when the deck is rebuilt: its tiles go.
void deckui::demoStop() {
  if (s_demo.timer) lv_timer_delete(s_demo.timer);
  s_demo.timer = nullptr;
  fxTry(-1);
}

static void demoStep(lv_timer_t* t) {
  static const uint16_t kWait[] = {250, 1900, 900, 1600, 1000};  // after touch, on, off, page turn, turn back
  TileRt* r = s_demo.tile >= 0 && s_demo.tile < (int)s_tiles.size() ? &s_tiles[s_demo.tile] : nullptr;
  // A real touch ends the demo, on whatever page the user is by then.
  int step = touchLastActivity() == s_demo.touch ? s_demo.step++ : 5;
  const bool home = activePageId() == s_demo.page;
  if (step == 0 && r && home) fxDemoTouch(*r);
  else if (step == 1 && r && home && s_demo.onOff) setTileOn(*r, true);
  else if (step >= 2 && r && s_demo.onOff && r->on) setTileOn(*r, false);
  // A page opened by a button closes when left, so it stays.
  if (step == 3 && home && s_btnChain.empty()) {
    s_demo.dir = slideBy(1, false) ? 1 : slideBy(-1, false) ? -1 : 0;
    if (s_demo.dir && sh.target >= 0 && sh.target < s_count && s_pages[sh.target].def) s_demo.to = s_pages[sh.target].def->id;
  } else if (step == 4 && s_demo.dir && !home && activePageId() == s_demo.to && !slideBy(-s_demo.dir, false) &&
             s_demo.tries++ < 10) {
    s_demo.step = 4;  // the page's picture is not ready, as just after a start
    return lv_timer_set_period(t, 300);
  }
  if (step < 5) return lv_timer_set_period(t, step == 1 && !s_demo.onOff ? 600 : kWait[step]);
  demoStop();
}

bool deckDemoFx(int set) {
  if (!s_disp || s_demo.timer || frameActive() || s_ed.root || s_qp.open || modalShown() || touchIsDown()) return false;
  s_demo.page = activePageId();
  s_demo.tile = -1;
  s_demo.to = "";
  s_demo.onOff = false;
  s_demo.dir = s_demo.tries = 0;
  // On and off only on a button without an entity; any other tile just shows the touch.
  for (const TileRt& r : s_tiles) {
    if (r.off || r.page != sh.active || s_demo.onOff) continue;
    s_demo.onOff = r.def->type == TILE_ACTION && !r.def->entity.length() && !r.on;
    if (s_demo.onOff || s_demo.tile < 0) s_demo.tile = (int)(&r - &s_tiles[0]);
  }
  s_demo.touch = touchLastActivity();
  s_demo.step = s_demo.tile >= 0 ? 0 : 3;
  s_demo.timer = lv_timer_create(demoStep, 30, nullptr);
  if (s_demo.timer) fxTry(set);
  return s_demo.timer != nullptr;
}

bool deckTestSwipe(int dir, bool vertical) {
  if (!s_disp || (dir != 1 && dir != -1)) return false;
  return slideBy(dir, vertical) || uiTilesSwipe(dir, vertical);
}

bool deckTestPanel(bool open) {
  if (!s_disp || open == s_qp.open) return false;
  if (!open) {
    closePanelAnimated();
    return true;
  }
  Src panel, page;
  int so, ph;
  if (!uiTryBeginPanel(true, panel, page, so, ph)) return false;
  if (!compBeginPanel(panel, page, so)) {
    releaseSwipe();
    return false;
  }
  compRelease(ph, 240, 1);
  return true;
}

namespace deck {

bool uiTryBeginSwipe(int dir, bool vertical, Src& a, Src& b, int& startOff, int& idxA) {
  portENTER_CRITICAL(&s_mux);
  const int cur = sh.active;
  const int c = cur < sh.count ? sh.col[cur] : 0;
  int target = -1, idxCur = 0, idxTarget = 0;
  if (vertical) {
    target = cur + dir;
    if (target < 0 || target >= sh.count || sh.col[target] != c) target = -1;
    idxCur = cur - sh.colFirst[c];
    idxTarget = idxCur + dir;
  } else if (c + dir >= 0 && c + dir < sh.nCols) {
    target = sh.colCur[c + dir];
    idxCur = c;
    idxTarget = c + dir;
  }
  int idxB;
  const bool ok = deckui::beginStripLocked(target, dir, vertical, idxCur, idxTarget, a, b, startOff, idxA, idxB);
  portEXIT_CRITICAL(&s_mux);
  return ok;
}

void uiSwipeAborted() { releaseSwipe(); }

volatile int s_tilesReq = 0;  // page + 1 uiTilesSwipe asked for, under s_mux

bool uiTilesSwipe(int dir, bool vertical) {
  portENTER_CRITICAL(&s_mux);
  const int cur = sh.active;
  const int c = cur < sh.count ? sh.col[cur] : 0;
  int target = -1;
  if (vertical) {
    target = cur + dir;
    if (target < 0 || target >= sh.count || sh.col[target] != c) target = -1;
  } else if (c + dir >= 0 && c + dir < sh.nCols) {
    target = sh.colCur[c + dir];
  }
  const bool ok = target >= 0 && (s_pageTiles || !sh.valid[target]) && sh.swipeEnabled && !sh.owned &&
                  !sh.panelOpen && !sh.modalOpen;
  if (ok) s_tilesReq = target + 1;
  portEXIT_CRITICAL(&s_mux);
  return ok;
}

// Loop: the page uiTilesSwipe asked for (goToPage takes a missing image first, or jumps).
void tilesSwipeTick() {
  portENTER_CRITICAL(&s_mux);
  const int t = s_tilesReq;
  s_tilesReq = 0;
  portEXIT_CRITICAL(&s_mux);
  if (t <= 0 || t > s_count || !s_pages[t - 1].def) return;
  goToPage(s_pages[t - 1].def->id);
}

bool uiSwipeOwnsTouch() {
  portENTER_CRITICAL(&s_mux);
  const bool own = sh.swipeEnabled && !sh.panelOpen && !sh.modalOpen;
  portEXIT_CRITICAL(&s_mux);
  return own;
}

bool uiSideEdge(int x) {
  const int w = logicalW(), strip = std::max(24, w / 24);
  return x < strip || x >= w - strip;
}

bool uiNoSwipeAt(int x, int y) {
  bool hit = false;
  const bool edge = uiSideEdge(x);
  portENTER_CRITICAL(&s_mux);
  const int n = sh.panelOpen || sh.modalOpen ? 0 : sh.nZones;  // those cover the tiles
  for (int i = 0; i < n && !hit; i++) {
    const Shared::Zone& z = sh.zones[i];
    hit = !(edge && z.slider) && x >= z.x1 && x <= z.x2 && y >= z.y1 && y <= z.y2;
  }
  portEXIT_CRITICAL(&s_mux);
  return hit;
}

bool uiTryBeginPanel(bool opening, Src& panel, Src& page, int& startOff, int& panelH) {
  bool ok = false;
  portENTER_CRITICAL(&s_mux);
  const int a = sh.active;
  if (sh.swipeEnabled && !sh.owned && !sh.modalOpen && sh.panelValid && !sh.panelBusy &&
      sh.panelOpen != opening) {
    if (opening) {
      page = {nullptr, 0, true};  // the live LVGL frame, no panel in it yet
      ok = true;
    } else if (sh.valid[a] && !sh.busy[a]) {
      page = sh.src[a];  // the page without the panel on top
      ok = true;
    }
    if (ok) {
      sh.owned = true;
      sh.gesture = opening ? Shared::GEST_PANEL_OPEN : Shared::GEST_PANEL_CLOSE;
      panel = sh.panelSrc;
      panelH = panel.h;
      startOff = opening ? 0 : panel.h;
    }
  }
  portEXIT_CRITICAL(&s_mux);
  return ok;
}

bool uiPanelIsOpen() {
  portENTER_CRITICAL(&s_mux);
  const bool open = sh.panelOpen;
  portEXIT_CRITICAL(&s_mux);
  return open;
}

bool uiPanelLocked() {
  portENTER_CRITICAL(&s_mux);
  const bool locked = sh.panelLocked && sh.swipeEnabled && !sh.modalOpen && !sh.panelOpen;
  if (locked) sh.panelAsk = true;
  portEXIT_CRITICAL(&s_mux);
  return locked;
}

bool uiPanelOff() {
  portENTER_CRITICAL(&s_mux);
  const bool off = sh.panelOff;
  portEXIT_CRITICAL(&s_mux);
  return off;
}

}  // namespace deck

void deckPrinterSettingsChanged() { deckui::s_prnSeen = 0; }
