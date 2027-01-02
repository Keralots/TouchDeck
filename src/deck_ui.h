// Deck UI: LVGL 9 on top of deck_panel. Swiping between pages is done by the
// compositor in deck_panel from cached page images, so LVGL never renders a
// full-screen transition. System screens (deck_sys) sit above the pages.
//
// Threading: every LVGL call happens in the Arduino loop task (deckTick and
// the functions below), the same task that serves the portal, so no LVGL
// locking is needed. The touch task only calls the thread-safe functions in
// namespace deck at the bottom.
#ifndef DECK_UI_H
#define DECK_UI_H

#include "deck_panel.h"
#include <ArduinoJson.h>

// Brings up the panel, LVGL, the pages and touch at the given rotation.
bool deckBegin(uint8_t rotation);
// Once per loop pass (displayTick()): slide landings, the touch wake, system
// screens, LVGL, page-image refresh.
void deckTick();
// Short message pill above the page dots (loop task only).
void deckToast(const char* text);
// The panel has a refresh clock, so animations can run every refresh (the 60 fps options under Appearance).
bool deckRefreshClock();
// Wake the screen and restart the presence sleep timer (loop task only).
void deckPresenceWake();
// Notification from REST or MQTT JSON (loop task only): id, title, message, icon,
// color, timeout, look, wake, dismiss. False with *err when the object is not valid.
enum NotifyLook : uint8_t { NOTIFY_BANNER = 0, NOTIFY_FULL };
bool deckNotify(JsonVariantConst in, String& err);
// The look a notification gets when it names none; persisted.
void deckSetNotifyLook(uint8_t look);
uint8_t deckNotifyLook();
// Printer settings changed: re-apply the printer tiles (loop task only).
void deckPrinterSettingsChanged();
// presenceSettings changed: follow the new entities, restart the timer.
void deckPresenceApply();
#if BOARD_HAS_ENCODER
struct EncoderPopupSettings;
void deckEncodersApply();
void deckEncoderPreview(size_t index, uint8_t position, uint8_t edge, const EncoderPopupSettings& settings);
#endif
// HA entity the LED's day level follows (deck.json "led"), "" = none.
String deckLedEntity();
// Store a new LED entity in deck.json and rebuild; "" unlinks.
bool deckSetLedEntity(const String& id, String& err);
// /api/status "presence": present, asleep, idle_s, sleep_min.
void deckPresenceJson(JsonObject out);
// Photo frame bench hooks, loop task only.
bool deckFrameCommand(const String& op);
void deckFrameJson(JsonObject out);
// Render pending LVGL changes now, from inside a long web handler (OTA).
void deckRefreshNow();
// Rotation changed in the portal: re-layout everything at the new size.
void deckApplyRotation(uint8_t rotation);
// Switch the colour theme (THEME_MIDNIGHT / THEME_DAYLIGHT / THEME_GLASS);
// rebuilds the pages.
void deckApplyTheme(uint8_t theme);
// A wallpaper file was replaced or removed (fileChanged), or the Glass
// sliders moved: Glass rebuilds the pages, re-reading the file if needed.
void deckReloadWallpaper(bool fileChanged);
// Bench hook (/api/deck/bench): render the shown page into its page image n
// times and time it.
bool deckBenchRender(int n, uint32_t& avgUs, uint32_t& maxUs);
// Visualizer spike counters as JSON; reset starts a new window.
// Bench timing (GET /api/deck/perf): panel counters since the last read and the
// loop passes slower than minUs, split by part. Rows are kept after a first read.
void deckPerfJson(String& out, uint32_t minUs);
extern uint32_t deckPerfWebUs, deckPerfPcUs;  // set by loop() before deckTick
// Portal save: validate, store /deck.json and rebuild the pages in place.
bool deckApplyConfig(const String& text, String& err);
// The hostname was chosen after the start page was built: build it again.
void deckHostnameChanged();
// Portal upload: load the MDI font stored at uploaded, keep it as the icon
// font and rebuild the pages with it. A bad file is deleted, the old font stays.
bool deckInstallIcons(const char* uploaded, String& err);
// Rebuild the pages without MDI, so its font file can be deleted.
void deckReleaseIcons();
// Portal upload: check the Tweenicons pack at uploaded, keep it and rebuild the pages.
// A bad one changes nothing; the uploaded file is gone either way.
bool deckInstallTween(const char* uploaded, String& err);
// Takes the pack off the tiles and off the flash, to make room for a new one.
bool deckDropTween();
bool deckInstallBrand(const char* font, const char* names, String& err);
bool deckRemoveBrand(String& err);
// PSRAM for a moment: drops the swipe image of the page furthest away, which is
// taken again later. False when there is none or a swipe is running.
bool deckFreeFarPageImage();
// Printers for the portal: config, whether secrets are stored, live status.
String deckPrintersJson();
// A PC's or the deck's own reading as a metric tile writes it: "3.5 GHz", "3d 4h".
struct PcSource;
struct PcMetric;
String deckMetricText(const PcSource* pc, const PcMetric& m);
// Re-read the printers' secrets after the portal stored new ones.
void deckPrintersReapply();
// General page switch: printers off drops their connections and hides their
// pages and tiles (deck.json and secrets stay); rebuilds the pages.
void deckSetPrinters(bool on);
// Top bar (page name, WiFi, clock) on the tiles pages; persisted.
void deckSetHeader(bool on);
bool deckHeaderVisible();
// Page dots over the pages; persisted.
void deckSetPageDots(bool on);
// The entity id line under a detail card's name (#15); persisted, on by default.
void deckSetCardIds(bool on);
bool deckCardIdsVisible();
// Finger swipes between pages (#15); Go to page tiles and Back to the home page still move. Persisted.
void deckSetPageSwipe(bool on);
bool deckPageSwipe();
bool deckPageDotsVisible();
// The quick panel from the top edge: open, behind the PIN (open while none is set), or off.
enum QuickPanelMode : uint8_t { QP_OPEN = 0, QP_PIN, QP_OFF };
void deckSetQuickPanel(QuickPanelMode mode);
QuickPanelMode deckQuickPanel();
// Minutes without a touch before the deck slides back to the home page, 0 = never; persisted.
// "Back to the home page" delay in seconds: 0 = off, else 10..86400.
bool deckHomeAfterValid(uint32_t seconds);
void deckSetHomeAfter(uint32_t seconds);
uint32_t deckHomeAfter();
// Language of the words the deck draws itself (src/lang); persisted, rebuilds the pages.
void deckSetLanguage(const char* code);
// Bench hook (/api/deck/swipe): run one full slide toward dir (to the next
// column, or vertical to the next page of the column) as if a finger had
// flung it. False when that page is not reachable right now.
bool deckTestSwipe(int dir, bool vertical);
// Bench hook (/api/deck/card): open the detail card of the tile with this id.
bool deckTestCard(const String& tileId, bool player = false);
// Bench hook (/api/deck/timer): start (seconds), add, pause, resume, cancel,
// act (a button of the open clock card); the timer's state.
bool deckTimerCommand(const String& op, int value);
void deckTimerJson(JsonObject o);
// Bench hook (/api/deck/live): the moving wallpaper details, counters since the last read.
void deckLiveJson(JsonObject o);
// fx bits 1 water, 2 stars, 4 shooting star; -1 / 0 keep a value.
void deckLiveSet(int fx, int everyMs, int meteorMin, int meteorMax);
// A clock style picked on the deck goes to the stored deck.json now.
void deckClockStyleFlush();
// Closes a live camera card: on the S3 it leaves too little to parse a layout.
void deckCameraMakeRoom();
// Bench hooks (/api/deck/tap, /api/deck/confirm): tap or hold a tile, answer
// its confirm card.
void deckPhotoDeleted(const String& path);  // photo tiles: this picture file is gone
bool deckTestTap(const String& tileId, bool hold);
// preset = 0-based light preset key of that tile (its tap on the tile).
bool deckTestPreset(const String& tileId, int preset);
bool deckTestConfirm(bool ok);
bool deckTestPin(const String& keys);
// Setup guide: plays the chosen animations on a tile of the page shown (touch,
// on, off), then turns the page and comes back. No action runs.
bool deckDemoFx(int set);  // 0..5, not stored; -1 = the stored one
// Bench hook (/api/deck/slide): a slider tile drag ending at pct.
bool deckTestSlide(const String& tileId, int pct);
// Bench hook (/api/deck/panel): open or close the quick panel with its slide.
bool deckTestPanel(bool open);
// Bench hook (/api/deck/edit): drive the on-device edit mode. op = open |
// move (tile = index on the page, cell x/y, size w/h, 0 = keep) | remove |
// done | cancel. False when the step is not possible.
bool deckTestEdit(const String& op, int tile, int x, int y, int w, int h);

namespace deck {
// Touch task: claim a swipe toward dir (+1 next page, -1 previous page).
// Fills the strip sources and the starting offset; false when there is no
// page that way, its image is not ready, or swiping is locked. vertical =
// within the column. idxA is the dot index of the strip's first page.
bool uiTryBeginSwipe(int dir, bool vertical, Src& a, Src& b, int& startOff, int& idxA);
// The compositor refused the drag after a uiTryBegin*() call succeeded.
void uiSwipeAborted();
// Touch task: true when a swipe on the pages is never a tap, even with no
// page that way (pages shown, no panel, card or editor over them).
bool uiSwipeOwnsTouch();
// Touch task: asks the loop for the page that way, when Page change is Tiles fly in or
// the page has no image to drag in; true = asked.
bool uiTilesSwipe(int dir, bool vertical);
void tilesSwipeTick();
// Touch task: true when (x, y) is on a slider tile of the shown page, where a
// drag moves the slider instead of the page (not in the side edge strips).
bool uiNoSwipeAt(int x, int y);
// x in the strip along the left or right screen edge where a drag on a slider
// tile still swipes the page.
bool uiSideEdge(int x);
// Touch task: claim a quick-panel drag (opening = pull down, else push up).
// Fills the panel image, the page under it, the starting offset and the
// panel height in rows.
bool uiTryBeginPanel(bool opening, Src& panel, Src& page, int& startOff, int& panelH);
bool uiPanelIsOpen();
// Touch task: the quick panel may not be pulled down now; the deck then asks for the PIN.
bool uiPanelLocked();
// Touch task: the quick panel is switched off, so the top edge is page area.
bool uiPanelOff();
}  // namespace deck

#endif  // DECK_UI_H
