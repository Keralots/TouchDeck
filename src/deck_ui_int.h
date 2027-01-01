// Internal to the deck UI (src/deck_ui*.cpp): shared types, state and helpers.
#pragma once
#include "deck_ui.h"
#include "deck_config.h"
#include "deck_bambu.h"
#include "deck_ha.h"
#include "deck_http.h"
#include "deck_icons.h"
#include "deck_tweenicons.h"
#include "deck_printers.h"
#include "deck_sys.h"
#include "deck_touch.h"
#include "deck_wall.h"
#include "lang/lang.h"
#include "deck_weather.h"
#include <src/misc/cache/instance/lv_image_cache.h>
#include "display_ui.h"
#include "settings.h"
#include "led.h"
#include "haptic.h"
#include "audio.h"
#include "pc_metrics.h"
#include "metric_format.h"
#include "debug_anim.h"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <lvgl.h>
#include <time.h>
#include <algorithm>
#include <functional>
#include <esp_heap_caps.h>
#include <new>
#include <vector>

using namespace deck;

namespace deckui {

constexpr int MAX_PAGES = MAX_DECK_PAGES;
constexpr int HEADER_H = 30;

constexpr uint32_t C_WARN = 0xE5A50A;
constexpr uint32_t C_CRIT = 0xE5484D;
constexpr uint32_t GLASS_BORDER_COLOR = 0xFFFFFF;
constexpr lv_opa_t GLASS_BORDER_OPA = LV_OPA_20;
constexpr int GLASS_BORDER_WIDTH = 1;

struct Page {
  lv_obj_t* root;
  lv_obj_t* title;
  lv_obj_t* clock;
  lv_obj_t* wifi;
  lv_obj_t* grid;
  lv_draw_buf_t* snap;
  lv_draw_buf_t* glass;  // Glass theme: the baked background
  std::vector<uint32_t> glassKey;  // empty until a bake finishes
  const PageDef* def;
  bool stale;
  bool wallBake;
  uint32_t snapMs;  // when snap was last taken
};

// Stable descriptors shared by tiles showing the same cover and size.
struct MediaArt {
  String id;
  int px = 0;
  lv_image_dsc_t dsc = {};
  uint8_t* pixels = nullptr;
  ~MediaArt() {
    lv_image_cache_drop(&dsc);
    heap_caps_free(pixels);
  }
};

// One tile on screen. LVGL user data holds the index into s_tiles.
constexpr int CLIM_MAX_MODES = 8;  // climate tiles: mode chips, same cap as the card's row
struct TileRt {
  const TileDef* def;
  int page;
  bool off;               // built but hidden: "when" not met or no room, takes no cell
  lv_obj_t* obj;
  lv_obj_t* name;
  lv_obj_t* sub;
  lv_obj_t* icon;
  lv_obj_t* chip;
  int iconPx;
  uint32_t iconCp;        // MDI codepoint shown, 0 = LVGL symbol
  bool on;
  bool gone;              // "stateText" hidden: the entity is unavailable, which still shows
  uint32_t haVersion;     // last HA entity version applied
  time_t attnAt;          // "attention": glows from then on, 0 = not in that state
  lv_opa_t attnOpa;       // the glow as drawn now
  float ringFrac;         // progress ring, 0 = none
  uint32_t ringRgb;
  // Metric and sensor charts
  lv_obj_t* unit;
  lv_obj_t* viz;          // chart or bar
  lv_chart_series_t* ser;
  int32_t* pts;           // chart points, LVGL heap
  uint8_t threshold;      // 0 = fine, 1 = warn, 2 = crit
  bool levelOk;           // sensor: a number inside its thresholds, shown in "okColor"
  uint8_t iconLevel;      // sensor "iconLevel": 0 = own icon colour, 1..2 = threshold, 3 = ok
  bool haIcon;            // sensor "iconFromHa": haIconRgb shown, from the entity's icon_color
  uint32_t haIconRgb;
  uint32_t historyVersion;
  const lv_font_t* valFont;  // metric value font picked by fitTile, shrinks per value
  int16_t valW;              // room for value + unit
  const lv_font_t* unitFont;  // unit font picked by fitTile
  bool besideName;           // chart or row: the value shares the line with the name
  uint8_t row;               // metric row: 1 = name and value, 2 = chart or bar between them
  char rowMax[7];            // widest number seen on a wide row as zeros ("0000.0"), its chart only shrinks
  int16_t chipRoom;          // sensor: icon width the reading may take over
  bool largeFit;             // "iconStyle": "large" layout in use
  int16_t largeH, largeNameH;  // large layout: content height, name height (the text block is centred)
  String nameText;           // sensor, button: the whole name (LVGL writes its dots into the label text)
  const lv_font_t* nameFont;  // largest name font, null = fixed one-line name
  int16_t nameArea, nameW;    // room for the name
  int16_t fitW, fitH;        // tile size the layout was fitted to
  // Slider tiles: the fill behind the content shows the level (0..1).
  lv_obj_t* fill;
  float frac;
  bool sliding;           // this press became a drag: no tap or hold action
  int16_t slX0;
  float slFrac0, slValue;
  struct Spark* spark;    // PC metric chart, drawn by the deck (see sparkPaint)
  lv_obj_t* detail;       // HTTP sensor: the "detail" line
  lv_obj_t* rows;         // HTTP sensor rows: one box per row (label, bar, value)
  int16_t rowH;           // height of one row box
  lv_obj_t* px[4];        // printer tiles: extra labels, swatches
  uint32_t prnKey;        // printer tiles: what the last apply showed, 0 = redraw
  uint8_t prnNozzle;      // auto nozzle tile: nozzle shown + 1, 0 = none yet
  struct PrnFx* pfx;      // printer tiles: counted reading and animations
  lv_obj_t* fx;           // touch effect running on this tile
  lv_obj_t* halo;         // on/off effect running on this tile
  lv_point_t press;       // last touch on the tile (screen coords), for effects
  uint32_t pressMs;
  // Clock tiles: hours in sub, then these two; the colon blinks.
  lv_obj_t* colon;
  lv_obj_t* mins;
  bool colonLit;
  lv_obj_t* pill;          // clock tiles: the running timer
  int16_t pillW;           // width the time leaves free for it
  lv_obj_t* cover;
  lv_obj_t* mediaButtons[3];
  lv_obj_t* mediaIcons[3];
  std::shared_ptr<MediaArt> art;
  String artWanted;
  uint32_t artAttempt;
  String artFailed;       // HA cover that failed (PNG, network): retried after 2 min
  int16_t coverPx;
  // camera.* tiles: the snapshot preview (#24)
  lv_obj_t* camSnap;
  std::shared_ptr<MediaArt> camArt;
  String camWanted;       // id of the snapshot asked for, "" = none in flight

  uint32_t camAsked;      // when that request went out
  uint32_t camNextMs;     // next snapshot due, 0 = not scheduled yet
  // Photo tiles
  lv_obj_t* photo;
  lv_obj_t* photoHint;    // the glyph shown without a picture
  lv_obj_t* photoNote;    // and why there is none
  lv_obj_t* photoVals;    // "values" line, null without them
  std::shared_ptr<MediaArt> photoArt;
  String photoKey;        // its PhotoState
  bool mediaFull;
  bool mediaVol;          // the volume row is shown
  bool mediaHa;           // the HA player is the source (auto tiles switch it)
  uint8_t mediaPx;        // transport icon size
  lv_obj_t* mediaDisc;    // accent disc behind play on bigger tiles
  lv_obj_t* srcBadge;     // HA player with inputs: the cover opens the player card
  const char* srcGlyph;   // icon on the badge now
  lv_obj_t* actBtns[3];   // BluOS: love, shuffle, repeat (by the title or in the transport row)
  lv_obj_t* actIcons[3];
  uint32_t actShown;      // glyph state bits last set
  lv_obj_t* nextRow;      // tall BluOS tiles: "Next" track, opens the card
  lv_obj_t* nextLabel;
  bool actRow;            // shuffle and repeat sit in the transport row
  lv_obj_t* volBar;       // volume pill: bar, drag and tap target in one
  lv_obj_t* volIcons[2];  // minus and plus on it
  bool volHeld;           // a drag or a held half is moving the level
  struct VizRt* vz;        // visualizer tiles: bar levels
  lv_obj_t* box;           // cover and preset tiles: holds icon, state and name beside the buttons
  lv_obj_t* coverBtns[3];  // cover tiles: up, stop, down
  lv_obj_t* climBtns[2];   // climate tiles: minus and plus for the setpoint
  lv_obj_t* climHero;      // climate tiles: the setpoint, big
  lv_obj_t* climDeg;       // climate tiles: its degree sign at the hero's top-right
  lv_obj_t* climSec[4];    // climate tiles: secondary line - thermometer, indoor temp, droplet, humidity
  lv_obj_t* climModeBtns[CLIM_MAX_MODES];  // climate tiles: hvac mode chips along the bottom edge
  lv_obj_t* presetBtns[MAX_LIGHT_PRESETS];  // light presets, as many as the tile has
  struct WxRt* wx;         // weather tiles: data and layout
  struct AnimRt* anim;     // "anim": Tweenicons player and its image
  struct ClockFx* cfx;     // clock tiles with a drawn style
  uint32_t sunKey;         // clock and weather tiles with "sun" or "moon": sunKey() as last drawn
  // Glass auto text: the colour picked from the picture under the tile.
  uint32_t autoText;
  bool hasAuto;
  lv_obj_t* frameObj;  // the shown frame this tile sits in (drawn without a background), else null
};

// A page frame: one card behind its tiles (FrameDef), first in its page grid.
struct FrameRt {
  const FrameDef* def;
  lv_obj_t* obj;
  std::vector<int32_t> lines;  // the divider rects drawn now (x, y, w, h each, frame content coords)
};

struct Shared {
  int active = 0;
  int count = 0;
  bool swipeEnabled = false;
  bool owned = false;      // a swipe owns the screen until its landing is handled
  bool valid[MAX_PAGES] = {};
  bool busy[MAX_PAGES] = {};
  Src src[MAX_PAGES] = {};
  // Each page's grid columns and where its grid starts (cascade page fx).
  uint8_t gridCols[MAX_PAGES] = {};
  int16_t gridTop[MAX_PAGES] = {};
  uint16_t gridCuts[MAX_PAGES] = {};  // column edges no tile crosses, bit k = edge k
  // Columns: adjacent pages of one group. colCur is the page a column shows
  // when it is swiped to (the one it showed last).
  int nCols = 0;
  int col[MAX_PAGES] = {};
  int colFirst[MAX_PAGES] = {};
  int colLen[MAX_PAGES] = {};
  int colCur[MAX_PAGES] = {};
  // What the current compositor gesture is, and for a page slide where it lands.
  enum Gesture : uint8_t { GEST_PAGE, GEST_PANEL_OPEN, GEST_PANEL_CLOSE } gesture = GEST_PAGE;
  int target = 0;
  bool panelOpen = false;
  bool modalOpen = false;  // detail card up: no swipes or panel
  bool panelValid = false;
  bool panelBusy = false;
  bool panelLocked = false;  // quick panel off or behind the PIN (deck_ui_pin.cpp)
  bool panelAsk = false;     // a pull-down hit the lock
  bool panelOff = false;     // quick panel off: the top edge swipes pages
  Src panelSrc = {};
  // Slider tiles of the shown page: a touch starting on one is a slider drag,
  // never a page swipe.
  struct Zone {
    int16_t x1, y1, x2, y2;
    bool slider;  // a slider tile: its side edge strip still swipes (uiSideEdge)
  } zones[MAX_PAGE_TILES] = {};
  int nZones = 0;
};

struct WishField {
  bool active = false, dirty = false;
  float value = 0;
  uint32_t order = 0, version = 0;
};
struct Wish {
  String entity;
  WishField on, level;
  uint32_t call = 0, sentMs = 0, levelMs = 0;
  uint32_t resultMs = 0, resultVersion = 0;
  float sentValue = 0, lastLevel = -1;
  bool sentLevel = false, levelSent = false, dragging = false;
  bool answered = false, timedOut = false, holding = false;
};

struct QuickPanel {
  lv_obj_t* scrim;
  lv_obj_t* box;
  lv_obj_t* wifi;
  lv_obj_t* pc;
  lv_obj_t* ha;
  lv_obj_t* ip;
  lv_obj_t* screenLbl;
  lv_obj_t* screenSlider;
  lv_obj_t* screenVal;
  lv_obj_t* lightLbl;
  lv_obj_t* lightSlider;
  lv_obj_t* lightVal;
  lv_obj_t* volSlider;  // nullptr without the Volume row
  lv_obj_t* volVal;
  lv_obj_t* nightBtn;
  lv_obj_t* headerBtn;
  lv_draw_buf_t* snap;
  lv_draw_buf_t* glass;  // Glass theme: frosted page under the open panel
  bool open;
  bool stale;
  uint32_t lastStatus;
  int rssi;  // shown on the WiFi chip, 0 = none yet
};

constexpr int NAME_LINE_SP = -2;  // Montserrat's line height has room for accents

constexpr uint32_t C_PRN_HEAT = 0xF5B83D;  // heating, light on

// The companion sends about once a second. The chart lags one sample and
// glides at the packet rate, so the newest reading walks in instead of the
// line jumping a column per packet. It eases toward the packet clock rather
// than snapping to it, so an early or late packet causes no jump; a few extra
// older samples keep the left edge on real data while it catches up.
constexpr int SPARK_FRAME_MS = 33;

// One clock for the animated tiles, so they share a frame: animDue says this
// loop pass draws one, animMs is the time it shows (see animClockTick).
extern bool s_animDue, s_animPainted;
extern bool s_animFastDue;  // every refresh, for the 60 fps options under Appearance
extern uint32_t s_animMs;
bool tilesShowing();
// Copies rects of an RGB565 page background (background coords; its origin at x0, y0 on
// screen) into both LVGL framebuffers and posts them without an LVGL render. Only for
// background nothing is drawn over. Loop task, between LVGL frames.
bool deckPaintDirect(const lv_draw_buf_t* bg, int x0, int y0, const lv_area_t* rects, int n);

constexpr uint32_t SPARK_SNAP_MS = 5000;

constexpr int SPARK_KEEP = PC_HISTORY_LEN + 4;

struct Spark {
  float v[SPARK_KEEP];      // oldest first
  uint8_t n;
  uint8_t head, cnt;        // the metric's history ring when last copied
  float off;                // right edge minus the newest sample, in samples (<= 0)
  float lo, hi;             // axis range the samples ask for
  float viewLo, viewHi;     // range on screen, eased toward lo / hi
  bool haveView;
  uint32_t rxMs;            // arrival of the newest sample
  uint32_t gapMs;           // average interval between samples
  uint32_t color;
  lv_draw_buf_t* buf;       // A8 coverage, the chart object's size; drawn in color
  int32_t key;              // glide step last painted, -1 = repaint
  bool painted;             // buf holds a chart (a repaint keeps the old one until then)
  bool dirty;               // new data since the last paint
  bool drawPaint;           // paint on the next draw: not gliding (another page, panel open)
  float paintLo, paintHi;
};

// Where each tile of a page lands: explicit cells first (in tile order), then
// the rest flow into the first free place that fits. The portal grid editor
// mirrors this rule (layout() in web/deck.js). Cells count in half cells.
struct Cell {
  bool placed;
  int x, y, w, h;
  bool off = false;  // printer tiles with printers disabled, "when" not met: no cell, stored pos untouched
};

struct EdTile {
  Cell c;
  bool removed;
  lv_obj_t* box;
};

struct EditState {
  lv_obj_t* root = nullptr;
  lv_obj_t* title = nullptr;
  lv_obj_t* ghost = nullptr;
  int cfgPage = -1;  // index into s_cfg.pages
  String name;
  int orient = 0, cols = 1, rows = 1, cw = 1, ch = 1;  // in half cells, px per half cell
  std::vector<EdTile> tiles;
  bool dirty = false;
  enum Pending : uint8_t { P_NONE, P_SAVE, P_CANCEL } pending = P_NONE;
  // The drag in progress: which tile, resize or move, where it would land.
  int k = -1;
  bool sizing = false, moved = false, ok = false;
  int swap = -1;
  Cell swapTo = {};  // where tile swap goes when the drag lands
  lv_point_t p0 = {};
  int bx0 = 0, by0 = 0;
  Cell to = {};
  // Tiles added from the picker: s_ed.tiles past the page's own get these.
  std::vector<TileDef> added;
};

struct PickRow {
  String id, name, state;
};

// deck_ui_bind.cpp
extern uint32_t s_prnSeen;
extern uint32_t s_prnGraceAt;
extern bool s_prnRebuild;
extern String s_keepPage;
extern std::vector<std::pair<String, String>> s_whenStates;
uint32_t tileTextRt(const TileRt& r);
uint32_t sensorColour(const TileRt& r, bool onTile = false);
uint32_t sensorLine(const TileRt& r);
uint8_t thresholdLevel(const TileDef& d, float value, uint8_t prev);
bool copyHistoryChart(const TileDef& d, uint8_t hours, uint32_t& version, lv_obj_t* chart, int32_t* points, float& lo, float& hi);
void applySensorHistory(TileRt& r);
String prettyState(const String& domain, const HaEntity& e, int8_t decimals = -1);
void formatReading(float v, char* out, size_t n);
bool formatDuration(float v, const String& unit, char* out, size_t n);
void formatValue(float v, int8_t decimals, char* out, size_t n);
String formatTemp(float v);
String climateWord(const String& s);
void climateWord(const char* s, char* out, size_t n);
bool climateRange(const HaEntity& e);
String climateTarget(const HaEntity& e);
void setTileOn(TileRt& r, bool on, const HaEntity* e = nullptr);
bool sliderDomain(const String& d);
float sliderFrac(const String& d, const HaEntity& e);
Wish* findWish(const String& entity);
bool levelControlsOn(const String& domain);
bool wishOn(const String& entity, const HaEntity& e);
float wishFrac(const String& entity, const HaEntity& e);
String wishText(const String& entity, const HaEntity& e, bool slider);
bool setWish(const String& entity, bool level, float value, bool dragging = false);
void holdLevel(const String& entity, float value);
void releaseLevel(const String& entity);
void dropWish(const String& entity);
void setSliderFill(TileRt& r, float frac);
void applyHaToTile(TileRt& r, bool force);
bool ledToHa(uint8_t v);
void haSync();
void pcCmdSync();
bool whenWanted(const WhenDef& w, const String& pcId);
bool whenWanted(const TileDef& t);
bool whenWanted(const PageDef& p);
bool buttonPageOpen(const String& id);  // a "when": "button" page that Go to page opened
void whenTrack();
void whenApply();
String rowUnit(const TileDef& d);
String rowText(const TileDef& d, size_t i, bool useTemplate);
void httpSync();
std::vector<String> entityIds();
#if BOARD_HAS_ENCODER
void encoderFocus(const TileRt& r);
void encoderClearTiles(bool rebuild = false);
void encoderTick();
void encoderAnimTick();
void encoderClimatePreview(const String& entity, float& low, float& high, const char*& mode);
#endif
void collectEntities();
void stopGestures();
void freePageImages();
bool frameActive();
bool frameIdle();
bool frameLive();  // page screensaver (#23): its page is up and live, input only wakes
void frameJumpTo(const String& id);  // page switch with no slide, the frame kept
bool frameOpenPage(const String& id);  // a "button" sleep page opens as Go to page would
void frameAbort();
bool frameSleep(bool sleep);
void frameTick();
// Page change with Tiles fly in: the wake animation to page `to`; false = not now, slide instead.
bool frameTransition(const String& to);
void frameCatchUp(const String& page);
String printerFollowOther(const String& leaving);  // another followed print's page, "" = none
void printerFreeHidden();  // frees a page whose printer is off (rebuild), when nothing is in hand
void tickWallpaper(bool underFrame);
void wallpaperWake();
void presenceTick();
void presenceWake();
uint8_t sleepDimLevel();  // "Dim to" as a backlight level
int sleepNightLevel();    // its night level, -1 = the same as by day
void presenceSleepNow();  // "Start screensaver": asleep from the finger's lift to the next wake
void presenceRestart();
void runAction(TileRt& r, const TileAction& a);
bool needsConfirm(const TileRt& r, const TileAction& a);
// The tile's "confirm" asks before a control; turnsOff: the control switches it off (#21).
bool confirmWanted(const TileDef& d, bool turnsOff);
const char* actionVerb(const TileRt& r, const TileAction& a);
void requestAction(TileRt& r, bool hold);
void tileEvent(lv_event_t* e);
const String& tilePcId(const TileDef& d);
void pcVolumeAsk(const String& pc, int pct);
int pcVolWanted(const String& pc);
bool pcIsOnline(const String& id);
void pcVolumeTick();
void sliderEvent(lv_event_t* e);

// deck_ui_panel.cpp
extern bool s_header;
extern bool s_pageDots;
extern bool s_cardIds;
extern volatile bool s_pageSwipe;
extern volatile bool s_pageTiles;
extern QuickPanelMode s_qpMode;
extern QuickPanel s_qp;
void qpMarkStale();
// The page under the panel changed: also drops a frost being made.
void qpMarkPageStale();
uint8_t& screenLevelRef();
bool qpWantVolume();
void qpSyncValues();
void qpUpdateStatus(bool force);
void qpCheckLayout();
lv_obj_t* qpButton(lv_obj_t* parent, int x, int y, int w, const char* text, bool checkable);
const uint16_t* lastFrame();
lv_draw_buf_t* frostedCopy(int x, int y, int w, int h, int rad);
void frostStyle(lv_obj_t* o, lv_draw_buf_t* glass);
void buildQuickPanel();
void destroyQuickPanel();
void showPanel(bool open);
void hidePanelNow();
// False when it did nothing (no panel, not stale, frost still on the worker).
bool refreshPanelSnapshot();
void closePanelAnimated();
void openPanelAnimated();

// deck_ui_card.cpp
extern lv_obj_t* s_modalCard;
extern lv_obj_t* s_modalScrim;
extern lv_obj_t* s_modalUnder;  // covers the page under a card
extern lv_draw_buf_t* s_modalGlass;
extern int s_modalTile;
extern int8_t s_confirmHold;
bool modalShown();
void cardUnderFree();
void fxCardPicFree();
void setModalOpen(bool open);
void deckToastShow(const char* text, uint32_t holdMs);
void dailyBarSync();
void closeModal();
void refreshModal();
bool modalTileOk();
const String& modalEntity();
bool climateHasSetpoint(const HaEntity& e);
float climateStep(const HaEntity& e);
bool climateAdjust(const HaEntity& e, int detents, float& low, float& high);
bool climateSendTemperature(const String& entity, float low, float high);
void climateCallFailed();
void openModal(int tileIdx);
void cleanPage();
void coverFill();
lv_obj_t* makeScrim(bool fill = true);
void onConfirmOk(lv_event_t*);
void openConfirm(int tileIdx, bool hold);
// Same card for a card or tile control: "<verb>?", OK runs run.
void openConfirmFor(int tileIdx, const String& verb, std::function<void(TileRt&)> run);
void openPrinterErrors(const String& title, const PrinterState& s);
void pairSync();

// deck_ui_fit.cpp
lv_obj_t* makeRoot(int w, int h);
uint32_t metricAccent(const TileDef& d);
uint32_t metricChart(const TileDef& d);
uint32_t tileText(const TileDef& d);
bool setText(lv_obj_t* l, const char* text);  // true when the text changed
int lineH(const lv_font_t* f);
int textH(const lv_font_t* f, int lines);
void showObj(lv_obj_t* o, bool on);
void setFont(lv_obj_t* o, const lv_font_t* f);
int textW(const char* text, const lv_font_t* f);
const lv_font_t* valueFont(const lv_font_t* from, const char* text, int room);
void fitNameText(TileRt& r);
const char* tileNameText(const TileRt& r);
void setTileName(TileRt& r, const char* text);
void fitName(lv_obj_t* name, const lv_font_t* f, int lines);
void fitChip(TileRt& r, int size, int px);
void layoutRows(TileRt& r);
void fitValue(TileRt& r);
void fitTile(TileRt& r);
void fitEvent(lv_event_t* e);
void fitButton(TileRt& r, int cw, int ch);

// deck_ui_cover.cpp
bool coverMoving(const HaEntity& e);
void coverCommand(const String& entity, int button);  // 0 up, 1 stop, 2 down
void applyCover(TileRt& r, const HaEntity& e);
lv_obj_t* coverButton(lv_obj_t* parent, uint32_t accent);  // the pad both cover and climate tiles use
void makeCoverButtons(TileRt& r, size_t idx, uint32_t accent);
void fitCover(TileRt& r, int cw, int ch);
void coverCardBuild(lv_obj_t* c, int cw, int y, uint32_t accent);
void coverCardRefresh(const String& entity, const HaEntity* e);
void coverCardClose();

// deck_ui_climate.cpp; the card's mode list (deck_ui_card.cpp) applies the tile's "modes"
std::vector<String> climateModeList(const TileDef& d, const HaEntity& e);
bool climateModeRow(const TileDef& d, const std::vector<String>& modes);
bool isClimateTile(const TileRt& r);  // a toggle tile bound to a climate entity
String climateTileText(const HaEntity& e, uint8_t temps);
void makeClimateButtons(TileRt& r, size_t idx);
void fitClimate(TileRt& r, int cw, int ch);
void applyClimate(TileRt& r, const HaEntity& e);
void climateTileFlush();  // a rebuild sends a setpoint still waiting for its call

// deck_ui_presets.cpp
bool hasPresets(const TileDef& d);
bool presetPress(const TileDef& d, int i);  // false when i is out of range or HA refused
void makePresetButtons(TileRt& r, size_t idx);
void fitPresets(TileRt& r, int cw, int ch);
void applyPresets(TileRt& r, const HaEntity& e);
void presetCardBuild(lv_obj_t* c, int cw, int y, const TileDef& d);
void presetCardRefresh(const TileDef& d, const HaEntity* e);
void presetCardClose();

// deck_ui_media.cpp
void mediaGlyph(lv_obj_t* label, const char* name, const char* fallback, int px);
void mediaTick(TileRt& r);
void applyMedia(TileRt& r);
void refreshPcMediaVolume(TileRt& r);
void mediaArtTick();
void mediaEvent(lv_event_t* e);
void mediaVolEvent(lv_event_t* e);
void mediaSrcEvent(lv_event_t* e);
void mediaActEvent(lv_event_t* e);
bool haPlaysInput(const HaEntity& e);
const char* sourceGlyph(const String& source, bool input);
String pictureId(const String& picture);

// deck_ui_player.cpp
bool playerCardOpen();
const String& playerCardEntity();
void openPlayerCard(TileRt& r, bool byKnob);
void playerCardClose();
void playerCardKnob(int detents, bool click);
void playerTick();
void playerArtTake(const std::shared_ptr<MediaArt>& art);
void playerCardHaChanged(const TileRt& r);
extern bool s_zonesDirty;
void fitMedia(TileRt& r, int cw, int ch);
void fitClock(TileRt& r, int cw, int ch);

// deck_ui_camera.cpp: the live card of a camera.* entity (#24).
struct CameraPick {
  String entity, label;
  uint8_t fps = 5;
  bool pinned = false;  // a tile of this camera asks for the PIN
};
bool cameraFind(const String& sel, CameraPick& out);  // sel: a tile's id, or any camera.* entity
bool cameraAwake();  // the screen is lit and on the deck, so a camera can show
bool cameraCardOpen();
void openCameraCard(TileRt& r);
void openCamera(const CameraPick& cam, const String& text, bool held);  // held: a notification closes it
void cameraOpenAsk(const String& sel);  // after the PIN where a tile wants one
void cameraCardText(const String& text);
void cameraCardClose();
void cameraMakeRoom();  // closes the card and frees its memory; a notification comes back later
void cameraTick();  // live frames to the card, snapshot schedule for the tiles
void cameraArtTake(const String& id, const std::shared_ptr<MediaArt>& art);  // a snapshot result, via mediaArtTick

// deck_ui_photo.cpp
void makePhotoContent(TileRt& r, lv_obj_t* t);
void fitPhoto(TileRt& r, int cw, int ch);
void photoReadings(TileRt& r);  // the states under the caption
void photoNext(TileRt& r);  // slideshow: another picture now
void photoTick();
void photoConfig();  // a new deck: whether tiles need the daily pictures

// deck_ui_agent.cpp
String agentTileSub();
void agentTileSync();

// deck_ui_viz.cpp
void vizFree(VizRt* v);
void makeVizContent(TileRt& r, lv_obj_t* t);
void fitViz(TileRt& r, int cw, int ch);
void vizDrawEvent(lv_event_t* e);
void vizTick();

// deck_ui_weather.cpp
// Clock tiles with a drawn style: deck_ui_clock.cpp.
void makeClockFx(TileRt& r, lv_obj_t* t);
void fitClockFx(TileRt& r, int cw, int ch);
void applyClockFx(TileRt& r, const char* h, const char* m, const char* ap, const char* date);
void clockFxTick();
void clockFxFree(ClockFx* c);
void makeClockContent(TileRt& r, lv_obj_t* t);
void clockRestyle(TileRt& r);  // after its def's style changed
bool clockStyleFits(const TileRt& r, int style);
bool clockInk(const TileRt& r, lv_area_t& time, lv_area_t& date);
void clockSkyDraw(lv_event_t* e);
void clockSkyTick(TileRt& r, const char* date);

// deck_ui_sun.cpp: sunrise and sunset at the weather place ("H:MM", today), the moon's phase.
bool sunToday(char rise[8], char set[8]);  // false: no place or time, or polar day and night
bool moonToday(char pct[6]);               // lit part, "74%"; false without the time
uint32_t sunKey();                         // changes with what the marks show, 0 = nothing
int sunMarkW(const lv_font_t* f, const char* hm);
void drawSunMark(lv_layer_t* L, const lv_font_t* f, int x, int y, bool up, const char* hm, lv_color_t text,
                 lv_opa_t opa);
int moonMarkW(const lv_font_t* f, const char* pct);  // pct null: the disc alone
void drawMoonMark(lv_layer_t* L, const lv_font_t* f, int x, int y, bool pct, lv_color_t text, lv_opa_t opa);

// deck_ui_clockcard.cpp
void openClockCard(int tileIdx);
void clockTap(lv_event_t* e);
void clockCardClosed();
bool clockCardScrim();
void clockTimerTick(bool systemScreen);
void clockStyleFlush();
void clockStyleDrop();
void digitInk(const lv_font_t* f, int& top, int& h);
void dateInk(const lv_font_t* f, int& top, int& h);
void wxFree(WxRt* w);
void makeWeatherContent(TileRt& r, lv_obj_t* t);
void fitWeather(TileRt& r, int cw, int ch);
void wxDrawEvent(lv_event_t* e);
void wxTap(lv_event_t* e);
void wxTick();

// Where a tile's icon colour comes from; rgb is unset for ICON_TEXT.
enum IconFrom : uint8_t { ICON_SENSOR, ICON_LIGHT, ICON_ON, ICON_TEXT, ICON_OFF, ICON_ACCENT };
struct IconLook {
  IconFrom from;
  uint32_t rgb;
  lv_opa_t opa;
};
IconLook tileIconLook(const TileRt& r, const HaEntity* e = nullptr);
lv_color_t iconInk(uint32_t accent);

// deck_ui_anim.cpp: Tweenicons icons on tiles ("anim")
constexpr int ANIM_MAX_PX = 96;  // a bare plain tile may grow its icon this far
void animCreate(TileRt& r);
void animFit(TileRt& r, int px);
// seen: the tile had a state before; the first one is shown without a transition.
void animSetActive(TileRt& r, bool active, bool seen = true);
void animWhen(TileRt& r);  // "iconState" with an entity: active while that one is in the state
void animPulse(TileRt& r);  // there and back once, for a button without a state
// A new reading: a pulse for a change of step or more, at most every everyMs.
void animValue(TileRt& r, float value, float step = 0.095f, uint32_t everyMs = 30000);
// Scenes, buttons and tags: their state is the time of the last use, a new one plays the icon.
bool animMomentary(const String& domain);
void animStamp(TileRt& r, const HaEntity& e);
void animFollow(TileRt& r, bool on);  // the tile was switched
void animColors(TileRt& r, const IconLook& look);
bool animHaActive(const TileRt& r, const HaEntity& e, bool control);
void animFree(AnimRt* a);
void animTick();
void attentionState(TileRt& r, const HaEntity& e);
void attentionDraw(lv_event_t* e);
void attentionTick();

// deck_ui_progress.cpp
void progressState(TileRt& r);
void progressSet(TileRt& r, float frac, uint32_t rgb);
void progressMake(lv_obj_t* t);

// deck_ui_live.cpp
void liveTick();
void wxSync();
// The weather now as a still icon (ARGB8888, square) and its temperature; false without fresh data.
bool wxNowIcon(lv_draw_buf_t* icon, char* temp, size_t n);
// The photo frame shows the weather; the loop calls wxSync when this flips.
inline bool wxFrameWanted() { return presenceSettings.frame && presenceSettings.frameClock && presenceSettings.frameWeather; }

// deck_ui_printer.cpp
void readPrinters();
bool printersJobActive();
bool printerWhenWanted(const WhenDef& w);
void makePrinterContent(TileRt& r, lv_obj_t* t);
void fitPrinter(TileRt& r, int cw, int ch);
void applyPrinterToTile(TileRt& r);
void printerTap(TileRt& r);
void printerEvents();
void printerFollowTick();
void printerToast();
void prnWake();
bool autoNavPending();
void autoNavTo(const String& id, bool rotation = false);
void heroTick();

// deck_ui_prnfx.cpp
void prnFxMake(TileRt& r, lv_obj_t* t);
void prnFxFree(PrnFx* f);
void prnFxFit(TileRt& r, int size);
// Fan tile: the picture's size, and its speed (0..100 %) and colour.
void prnFanFit(TileRt& r, int size);
void prnFanSet(TileRt& r, uint8_t pct, uint32_t rgb, lv_opa_t opa);
// AMS climate tile: the rising drying waves in place of its icon (size via prnFanFit).
bool prnDrySet(TileRt& r, bool on, uint32_t rgb);  // true when they show
void prnTempSet(TileRt& r, float now, float target, float scale, uint32_t color);
// The next prnTempSet shows its reading at once, without counting or a reach glint.
void prnTempJump(TileRt& r);
void prnFilamentSet(TileRt& r, bool has, uint32_t rgb, bool clear, bool feeding, bool printing,
                    const char* name);
// The hero's nozzle (r.detail): its colour, and its centre in px from the top of
// the tile, fractions included. true when that drew something. due: every second
// refresh; between them only a step of 3/4 px or more is drawn (a tall tile).
constexpr int HERO_DOT = 22;  // the nozzle's picture, with its glow
void prnDotSet(TileRt& r, uint32_t rgb);
bool prnDotMove(TileRt& r, float y, bool due);
bool prnFxTick(uint32_t now, bool lit);
bool prnFanTick(uint32_t now, bool lit);

// deck_ui_metric.cpp
extern uint32_t s_sparkPaintMs;
void sparkFree(Spark* s);
bool sparkRender(TileRt& r, uint32_t now, bool ease, uint32_t dtMs);
void sparkDrawEvent(lv_event_t* e);
void sparkSizeEvent(lv_event_t* e);
bool applyPcToTile(TileRt& r);  // true when the tile changed
// A metric tile's source: the deck itself for "pc": "@deck", else a PC.
const PcSource* metricSource(const TileDef& d);
String metricRowText(const TileDef& d, size_t i);  // metric rows: row i's value text
lv_obj_t* makeRows(lv_obj_t* t, const TileDef& d);
lv_obj_t* makeDetail(lv_obj_t* t, const TileDef& d);
void makeMetricContent(TileRt& r, lv_obj_t* t);
void applyPcStateToTile(TileRt& r);
void applyClock(TileRt& r);
void pcSync(bool force);

// deck_ui_tile.cpp
String entityDomain(const String& entity);
uint32_t domainColor(const String& domain);
uint32_t showIcon(lv_obj_t* label, const TileDef& d, const HaEntity* e, bool on, int px, uint32_t shown);
void tileIconColor(TileRt& r, const HaEntity* e = nullptr);
String tileLabel(const TileDef& t);
String tileTitle(const TileDef& t);  // the same, but Home Assistant's name before the entity id
bool tileNameless(const TileDef& t);  // no name on the tile: hidden, or an action with nothing to name it
String tileSub(const TileRt& r);
void markPageStale(int page);
// Fresh image of a page into its swipe buffer (sh.src); false while a gesture owns them.
bool snapPage(int page, bool needed = false);
extern uint32_t s_gen;  // UI generation, see compSetHoldGen
uint32_t tileBg(const TileDef& d);
uint32_t tileAccent(const TileDef& def);
int tileTint(const TileDef& d);
uint32_t onTextColor(const TileDef& def, bool glass);
void makeTile(lv_obj_t* grid, const TileDef& def, int page, int col, int row, int w, int h);
TileRt* tileOf(lv_obj_t* o);
uint32_t tileOnFill(const TileDef& d);
// Tile frames: built hidden before the page's tiles, then shown around them by
// placeFrames, which returns the page area (screen coords) whose look changed.
extern std::vector<FrameRt> s_frames;
void makeFrames(Page& p);
bool placeFrames(Page& p, const std::vector<Cell>& cells, lv_area_t& changed);
const FrameRt* frameOf(lv_obj_t* o);
uint32_t frameBg(const FrameDef& f);
int frameTint(const FrameDef& f);
// Tile animations (deck_ui_fx.cpp).
PageFx fxPage();  // the compositor's effect: a slide when Tiles fly in is set
constexpr uint8_t FX_PAGE_TILES = 5;  // "fxPage": the wake animation, not a compositor strip
bool fxPageTiles();
int tileOnOpa(const TileDef& d);
void fxQuiet(bool building);  // true while pages are built, false when done: 800 ms more
void fxPressed(lv_event_t* e);
void fxRipple(TileRt& r, lv_point_t p);  // the touch effect, p in screen coords
void fxTry(int set);  // the demo plays this set (0..5) without storing it, -1 = the stored one
void fxDemoTouch(TileRt& r);  // a touch in the middle of the tile, press and release
bool fxCancelRipples();  // true when one was running
void fxBeforeTileOn(TileRt& r, bool on);  // before the CHECKED state changes
void fxTileOn(TileRt& r, bool wasOn);
void fxLevelOn(TileRt& r, bool on);  // a slider tile went on or off
void fxCardOpenBegin(int tileIdx, deck::FrameRect to, int r1);
void fxCardOpen(lv_obj_t* card, int tileIdx);
void fxCardClose(lv_obj_t* card, int tileIdx);

// deck_ui_glass.cpp
std::vector<uint32_t> glassKey(Page& p);
void autoTextPage(Page& p);
bool bakeGlass(Page& p, const lv_area_t* only = nullptr);
// The same bake on a worker task. Take: a finished one was consumed; page is
// the page that now shows it, -1 when its tiles moved meanwhile.
bool glassBakeStart(int page);
bool glassBakeRunning();
bool glassBakeTake(int& page, uint32_t& ms);
// Before the wallpaper images or the pages are freed.
void glassBakeStop();
void glassBakeRelease();

// deck_ui_edit.cpp
extern EditState s_ed;
extern lv_obj_t* s_pick;
extern std::vector<PickRow> s_pickRows;
bool edApply(int k, Cell c, bool sizing);
void edLayout();
void edRemove(int k);
bool edAdd(const String& entity, const String& name);
void pickClose();
void pickFill(int dom, size_t first);
void pickOpen(int dom);
void pinPadAsk(const char* title, std::function<void()> then);
void pinPadClosed();
void pinTick();
// deck_ui_notify.cpp
extern uint8_t s_notifyLook;
void notifyTick();
void notifyClosed();
void notifyTeardown();
void notifyHideBanner(bool hide);
bool notifyBannerShown();
bool notifyFullOpen();
// deck_ui_printer.cpp: a print follow holds this page (the home timeout leaves it alone).
bool printerFollowHolds(const String& pageId);
// deck_ui_mqtt.cpp: text the deck fonts can draw, at most 200 bytes.
String fontSafeText(const String& text);
bool editAllowed();
// Runs it now, after the PIN, or not at all; quiet: no "locked" toast (a hold, often by accident).
void editGuard(std::function<void()> then, bool quiet = false);
bool tilePinned(const TileDef& d);  // "confirm": "pin" while a PIN is set
bool tileOpen(const TileRt& r);     // it may act now
void tileGuard(TileRt& r, std::function<void(TileRt&)> then);  // runs it now or after the PIN
bool deckTestPinKeys(const String& keys);
void edOpen(int page);
void edClose();
void edFinish();

// deck_ui.cpp
extern uint8_t s_theme;
extern uint32_t C_BG, C_TILE, C_TILE_PRESSED, C_TILE_LINE, C_CHIP, C_TEXT, C_TEXT_ON, C_TITLE, C_CLOCK, C_OK, C_DIM, C_PANEL, C_TRACK, C_BUTTON;
extern lv_display_t* s_disp;
extern DeckConfig s_cfg;
extern Page s_pages[MAX_PAGES];
extern std::vector<TileRt> s_tiles;
extern int s_count;
extern uint32_t s_gen;
extern uint32_t s_lastSnapMs;
extern uint32_t s_snapUsMax;
extern uint32_t s_passT0;  // start of this deck loop pass (micros)
extern lv_style_transition_dsc_t s_pressTrans;
extern portMUX_TYPE s_mux;
extern Shared sh;
void styleIconChip(lv_obj_t* chip, uint32_t accent);
bool slideBy(int dir, bool vertical);
int homePage();
void goToPage(const String& id);
int pageIndexOf(const String& id);
String activePageId();
void placeTiles(const PageDef& def, int orient, std::vector<Cell>& out);
void setPager(int page);
void releaseSwipe();
bool sparkGliding();
void setHeader(bool on);

}  // namespace deckui
