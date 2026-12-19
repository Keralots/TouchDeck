// Deck UI: the live card of a camera.* entity (#24), opened by its tile or a
// notification, and the snapshot previews the tiles keep. The stream itself lives in deck_camera; this file only draws.
#include "deck_ui_int.h"
#include "deck_camera.h"

namespace deckui {
namespace {

constexpr uint32_t CAM_IDLE_CLOSE_MS = 30000;  // no touch for this long closes the live card (#24)

constexpr uint32_t CAM_STALE_MS = 10000;       // no new picture for this long: say it is not live

struct CameraCard {
  String entity;             // "" = no card
  bool held = false;         // a notification owns the card and its time
  bool pinned = false;       // a tile of this camera has a PIN
  lv_obj_t* img[CAM_STRIPS] = {};  // the picture, strip under strip
  lv_obj_t* status = nullptr;
  lv_obj_t* name = nullptr;
  lv_obj_t* stale = nullptr;
  uint32_t lastAct = 0;      // opened or last touched
  uint32_t touchSeen = 0;    // touchLastActivity() then
  uint32_t frameMs = 0;      // when the picture on screen came
  lv_image_dsc_t dsc[CAM_STRIPS] = {};  // point at the frame camLatestFrame handed us
  uint32_t gen = 0;          // frame shown now, 0 = none yet
  bool live = false;         // a frame has been on screen since the card opened
  bool failed = false;       // opened with no way to stream (no endpoint, HA down): straight to the label (#24)
};
CameraCard s_cc;

// Home Assistant's camera proxy: one URL streams, the other gives a still.
bool cameraSource(const String& entity, CamSource& src) {
  String host, token, err;
  uint16_t port;
  if (!haEndpoint(host, port, token, err) || !token.length()) return false;
  src.url = haBaseUrl() + "/api/camera_proxy_stream/" + entity;
  src.stillUrl = haBaseUrl() + "/api/camera_proxy/" + entity;
  src.token = token;
  return true;
}

lv_obj_t* pill(lv_obj_t* parent) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, &deck_font_14, 0);
  lv_obj_set_style_text_color(l, lv_color_white(), 0);
  lv_obj_set_style_bg_color(l, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(l, LV_OPA_60, 0);
  lv_obj_set_style_radius(l, 14, 0);
  lv_obj_set_style_pad_hor(l, 12, 0);
  lv_obj_set_style_pad_ver(l, 5, 0);
  return l;
}

// Full screen and opaque: no copy of the page behind it, the frames need that PSRAM.
void build(int cw, int ch) {
  cardUnderFree();
  s_modalUnder = lv_obj_create(lv_screen_active());  // keeps the page from being drawn under the card
  lv_obj_remove_style_all(s_modalUnder);
  lv_obj_add_flag(s_modalUnder, (lv_obj_flag_t)(LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING));
  lv_obj_remove_flag(s_modalUnder, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_set_size(s_modalUnder, cw, ch);
  lv_obj_set_style_bg_color(s_modalUnder, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(s_modalUnder, LV_OPA_COVER, 0);
  lv_obj_t* c = lv_obj_create(lv_layer_top());
  s_modalCard = c;
  lv_obj_remove_style_all(c);
  lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);  // a tap on the card does not reach the scrim
  lv_obj_set_size(c, cw, ch);
  lv_obj_center(c);
  lv_obj_set_style_bg_color(c, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);

  // The picture fills the card; the name and close float over it.
  for (lv_obj_t*& img : s_cc.img) {
    img = lv_image_create(c);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
    showObj(img, false);
  }

  s_cc.status = lv_label_create(c);
  lv_obj_set_style_text_font(s_cc.status, &deck_font_14, 0);
  lv_obj_set_style_text_color(s_cc.status, lv_color_white(), 0);
  lv_obj_set_style_text_opa(s_cc.status, LV_OPA_70, 0);
  lv_label_set_text(s_cc.status, tx(L_CONNECTING));
  lv_obj_center(s_cc.status);

  s_cc.name = pill(c);
  lv_label_set_long_mode(s_cc.name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_align(s_cc.name, LV_ALIGN_TOP_LEFT, 10, 10);
  s_cc.stale = pill(c);
  lv_label_set_text(s_cc.stale, tx(L_CAM_NOT_LIVE));
  lv_obj_align(s_cc.stale, LV_ALIGN_BOTTOM_LEFT, 10, -10);
  showObj(s_cc.stale, false);

  lv_obj_t* close = lv_obj_create(c);
  lv_obj_remove_style_all(close);
  lv_obj_remove_flag(close, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(close, 44, 44);
  lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(close, 12);  // the touch target reaches past the circle, like other small buttons
  lv_obj_set_style_radius(close, 22, 0);
  lv_obj_set_style_bg_color(close, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(close, LV_OPA_60, 0);
  lv_obj_set_style_bg_color(close, lv_color_hex(C_TILE_PRESSED), LV_STATE_PRESSED);
  lv_obj_add_event_cb(close, [](lv_event_t*) { closeModal(); }, LV_EVENT_SHORT_CLICKED, nullptr);
  lv_obj_t* x = lv_label_create(close);
  mediaGlyph(x, "close", "X", 22);
  lv_obj_set_style_text_color(x, lv_color_white(), 0);  // the glyph follows the label colour
  lv_obj_center(x);
  lv_obj_align(close, LV_ALIGN_TOP_RIGHT, -10, 10);
}

// The card's own frames: flip to the newest complete one each pass.
void cardFrameTick() {
  CamFrame f;
  if (camLatestFrame(f) && f.gen != s_cc.gen) {
    // The slot stays ours until the next call hands another one, and LVGL draws
    // this pass before anything can take it back.
    const int x = (lv_obj_get_width(s_modalCard) - f.w) / 2, y = (lv_obj_get_height(s_modalCard) - f.h) / 2;
    for (int i = 0; i < CAM_STRIPS; i++) {
      const int rows = min(f.stripH, f.h - i * f.stripH);
      showObj(s_cc.img[i], rows > 0);
      if (rows <= 0) continue;
      lv_image_dsc_t& d = s_cc.dsc[i];
      d.header.magic = LV_IMAGE_HEADER_MAGIC;
      d.header.cf = LV_COLOR_FORMAT_RGB565;
      d.header.w = f.w;
      d.header.h = rows;
      d.header.stride = f.w * 2;
      d.data_size = (size_t)f.w * rows * 2;
      d.data = f.strip[i];
      lv_image_set_src(s_cc.img[i], &d);
      lv_obj_set_pos(s_cc.img[i], x, y + i * f.stripH);
    }
    s_cc.gen = f.gen;
    s_cc.live = true;
    s_cc.frameMs = millis();
  }
  // Once a picture is on screen it stays; an old one is marked, not covered.
  const char* msg = nullptr;
  if (!s_cc.live)
    msg = tx(s_cc.failed || camStreamFailing() ? L_CAM_UNAVAILABLE
             : camStatus() == CAM_STALLED      ? L_CAM_NO_SIGNAL
                                               : L_CONNECTING);
  if (setText(s_cc.status, msg ? msg : "")) showObj(s_cc.status, msg != nullptr);
  const bool stale = s_cc.live && millis() - s_cc.frameMs > CAM_STALE_MS;
  if (stale == lv_obj_has_flag(s_cc.stale, LV_OBJ_FLAG_HIDDEN)) showObj(s_cc.stale, stale);
}

// Tile snapshots: one at a time through the art worker, like media covers.
void snapshotTick() {
  static size_t next = 0;      // the tile after the last one served goes first: a slow camera starves none
  static uint32_t busyMs = 0;  // when the worker was last found busy
  const uint32_t now = millis();
  if (now - busyMs < 100) return;
  for (size_t k = 0; k < s_tiles.size(); k++) {
    const size_t i = (next + k) % s_tiles.size();
    TileRt& r = s_tiles[i];
    if (!r.camSnap || !r.def->entity.startsWith("camera.") || !r.def->camera.snapSecs) continue;
    if (r.off || r.page != sh.active) continue;  // only fetch while the tile is on screen (#24 review)
    if (r.camWanted.length()) {
      // The worker always answers; this only guards against a lost result.
      if ((int32_t)(now - r.camAsked) < 15000) continue;
      r.camWanted = "";
      r.camNextMs = now;  // due until the worker takes it
    } else if (!r.camNextMs) {  // first pass: spread the tiles' first fetches apart
      r.camNextMs = now + (uint32_t)(i % 8) * 700;
      continue;
    } else if ((int32_t)(now - r.camNextMs) < 0) {
      continue;
    }
    int w = lv_obj_get_width(r.obj), h = lv_obj_get_height(r.obj);
    if (w <= 0 || h <= 0) continue;  // not laid out yet
    lv_obj_set_size(r.camSnap, w, h);  // the whole tile, past its padding
    lv_image_set_inner_align(r.camSnap, LV_IMAGE_ALIGN_COVER);
    const int side = max(w, h);
    if (side > BOARD_MEDIA_ART_MAX) {  // a smaller picture, scaled up by the tile
      w = w * BOARD_MEDIA_ART_MAX / side;
      h = h * BOARD_MEDIA_ART_MAX / side;
    }
    w = max(w, 32);
    h = max(h, 32);
    CamSource src;
    if (!cameraSource(r.def->entity, src)) {
      r.camNextMs = now + 60000;  // HA not up: ask again in a minute
      continue;
    }
    const String id = pictureId(src.stillUrl) + "-" + String(w) + "x" + String(h);  // unique per source and size
    if (!httpCameraFetch(src.stillUrl, id.c_str(), w, h, src.token)) {
      next = i;  // busy with a cover or another still: this tile keeps its turn
      busyMs = now;
      return;
    }
    next = i + 1;
    r.camWanted = id;
    r.camAsked = now;
    r.camNextMs = now + (uint32_t)r.def->camera.snapSecs * 1000;
    return;  // the worker takes one at a time
  }
}

}  // namespace

bool cameraCardOpen() { return s_cc.entity.length() && s_modalCard; }

bool cameraAwake() { return getScreenState() == SCREEN_DECK && !manualDisplayOff() && !idleSleepActive(); }

// Every page counts, also one hidden now: a PIN on any tile of the camera locks it.
bool cameraFind(const String& sel, CameraPick& out) {
  out = CameraPick();
  if (!sel.length()) return false;
  for (const PageDef& p : s_cfg.pages)
    for (const TileDef& t : p.tiles) {
      if (!t.entity.startsWith("camera.") || (sel != t.id && sel != t.entity)) continue;
      if (out.entity.length()) continue;
      out.entity = t.entity;
      out.label = tileTitle(t);
      out.fps = t.camera.fps;
    }
  if (!out.entity.length()) {  // no tile: any camera Home Assistant has
    if (!sel.startsWith("camera.") || sel.length() < 8) return false;
    for (size_t i = 7; i < sel.length(); i++)
      if (!islower((unsigned char)sel[i]) && !isdigit((unsigned char)sel[i]) && sel[i] != '_') return false;
    out.entity = sel;
    out.label = sel.substring(7);
    out.label.replace('_', ' ');
    return true;
  }
  for (const PageDef& p : s_cfg.pages)
    for (const TileDef& t : p.tiles)
      if (t.entity == out.entity && tilePinned(t)) out.pinned = true;
  return true;
}

void cameraCardText(const String& text) {
  if (!cameraCardOpen()) return;
  lv_obj_set_width(s_cc.name, min(logicalW() - 130, textW(text.c_str(), &deck_font_14) + 24));
  lv_label_set_text(s_cc.name, text.c_str());
  // Two lines at most, the rest as dots.
  lv_obj_set_height(s_cc.name, LV_SIZE_CONTENT);
  lv_obj_update_layout(s_cc.name);
  const int two = 2 * lv_font_get_line_height(&deck_font_14) + 10;
  if (lv_obj_get_height(s_cc.name) > two) lv_obj_set_height(s_cc.name, two);
}

void openCamera(const CameraPick& cam, const String& text, bool held) {
  if (cameraCardOpen() && s_cc.entity == cam.entity) {
    s_cc.held |= held;
    cameraCardText(text);
    return;
  }
  CamSource src;
  // With the link down there is nothing to stream: open straight into the failure state (#24).
  const bool canStream = haLink() == HA_CONNECTED && cameraSource(cam.entity, src);
  const CameraPick c = cam;  // closeModal may end what it came from
  closeModal();
  cleanPage();
  s_cc = CameraCard();
  s_cc.entity = c.entity;
  s_cc.held = held;
  s_cc.pinned = c.pinned;
  const int cw = logicalW(), ch = logicalH();
  build(cw, ch);
  cameraCardText(text);
  s_cc.lastAct = millis();
  s_cc.touchSeen = touchLastActivity();
  if (canStream) {
    if (!camStart(src, cw, ch, c.fps)) s_cc.failed = true;
  } else {
    // No endpoint or HA down: show the label at once and try nothing (#24).
    s_cc.failed = true;
  }
  setModalOpen(true);
}

void openCameraCard(TileRt& r) {
  CameraPick c;
  cameraFind(r.def->entity, c);  // for its PIN
  c.entity = r.def->entity;
  c.label = tileTitle(*r.def);
  c.fps = r.def->camera.fps;
  openCamera(c, c.label, false);
}

void cameraOpenAsk(const String& sel) {
  CameraPick c;
  if (!cameraFind(sel, c)) return;
  if (c.pinned) pinPadAsk(c.label.c_str(), [c]() { openCamera(c, c.label, false); });
  else openCamera(c, c.label, false);
}

void cameraCardClose() {
  if (!s_cc.entity.length()) return;
  if (s_modalCard)  // camStop voids its frame
    for (lv_obj_t* img : s_cc.img) lv_image_set_src(img, nullptr);
  camStop();
  s_cc = CameraCard();
}

void cameraMakeRoom() {
  if (cameraCardOpen()) notifyTeardown();
  if (cameraCardOpen()) closeModal();
  camWaitFree(1500);
}

// The loop: card frames and the tiles' snapshot schedule.
void cameraTick() {
  const bool awake = cameraAwake();
  if (s_cc.entity.length() && !cameraCardOpen()) cameraCardClose();  // another card replaced it
  // The feed must not keep fetching while the panel sleeps (#24).
  // A PIN card also goes when night turns the light off; a doorbell stays for the touch that wakes the screen.
  if (cameraCardOpen() && (!awake || (s_cc.pinned && displaySleepingForTouch()))) closeModal();
  if (cameraCardOpen()) {
    cardFrameTick();
    // No touch for a while closes the card by itself; touching keeps it open (#24).
    const uint32_t touch = touchLastActivity();
    if (touch != s_cc.touchSeen) {
      s_cc.touchSeen = touch;
      s_cc.lastAct = millis();
    }
    if (!s_cc.held && millis() - s_cc.lastAct >= CAM_IDLE_CLOSE_MS) closeModal();
  }
  // A live stream is already using the radio; snapshots wait for the card to close,
  // and so does a sleeping panel.
  else if (awake) snapshotTick();
}

// A snapshot result from mediaArtTick, failure included (art null).
void cameraArtTake(const String& id, const std::shared_ptr<MediaArt>& art) {
  for (TileRt& r : s_tiles) {
    if (!r.camSnap || r.camWanted != id) continue;
    r.camWanted = "";
    if (art) {
      r.camArt = art;
      lv_image_set_src(r.camSnap, &art->dsc);
      showObj(r.camSnap, true);
      markPageStale(r.page);
    } else {
      // A failed still should not wait a full period to try again.
      r.camNextMs = millis() + 30000;
    }
    return;
  }
}

}  // namespace deckui
