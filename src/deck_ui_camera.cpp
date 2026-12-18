// Deck UI: the live card of a camera.* tile (#24) and the snapshot previews the
// tiles keep. The stream itself lives in deck_camera; this file only draws.
#include "deck_ui_int.h"
#include "deck_camera.h"

namespace deckui {
namespace {

constexpr uint32_t CAM_IDLE_CLOSE_MS = 30000;  // no touch for this long closes the live card (#24)

struct CameraCard {
  int tile = -1;
  lv_obj_t* img = nullptr;
  lv_obj_t* status = nullptr;
  uint32_t lastAct = 0;      // last touch seen while open
  lv_image_dsc_t dsc = {};   // points at the frame slot camLatestFrame handed us
  uint32_t gen = 0;          // frame shown now, 0 = none yet
  bool live = false;         // a frame has been on screen since the card opened
  bool failed = false;       // opened with no way to stream (no endpoint, HA down): straight to the label (#24)
};
CameraCard s_cc;

TileRt* cardTile() { return s_cc.tile >= 0 && s_cc.tile < (int)s_tiles.size() ? &s_tiles[s_cc.tile] : nullptr; }

// The stream's home: Home Assistant's camera proxy.
bool cameraSource(const TileDef& d, CamSource& src, String& err) {
  String host, token;
  uint16_t port;
  if (!haEndpoint(host, port, token, err) || !token.length()) return false;
  src.url = haBaseUrl() + "/api/camera_proxy_stream/" + d.entity;
  // The same Bearer token covers the still proxy, so fallback mode needs no extra auth (#24).
  src.stillUrl = haBaseUrl() + "/api/camera_proxy/" + d.entity;
  src.token = token;
  src.entity = d.entity;  // the wake service needs it (#24)
  return true;
}

// The still's URL: the proxy wants the token in the query (the art worker sends no headers).
bool snapshotUrl(const TileDef& d, String& url, String& auth) {
  String host, token, err;
  uint16_t port;
  if (!haEndpoint(host, port, token, err) || !token.length()) return false;
  // Bearer header first: recent Home Assistant releases reject query-param tokens.
  url = haBaseUrl() + "/api/camera_proxy/" + d.entity;
  auth = "Bearer " + token;
  return true;
}

// Full screen and opaque: no copy of the page behind it, the frames need that PSRAM.
void build(TileRt& r, int cw, int ch) {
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
  s_cc.img = lv_image_create(c);
  lv_obj_remove_flag(s_cc.img, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_size(s_cc.img, cw, ch);
  lv_image_set_inner_align(s_cc.img, LV_IMAGE_ALIGN_CENTER);
  showObj(s_cc.img, false);

  s_cc.status = lv_label_create(c);
  lv_obj_set_style_text_font(s_cc.status, &deck_font_14, 0);
  lv_obj_set_style_text_color(s_cc.status, lv_color_white(), 0);
  lv_obj_set_style_text_opa(s_cc.status, LV_OPA_70, 0);
  lv_label_set_text(s_cc.status, tx(L_CONNECTING));
  lv_obj_center(s_cc.status);

  lv_obj_t* name = lv_label_create(c);
  lv_obj_set_style_text_font(name, &deck_font_14, 0);
  lv_obj_set_style_bg_color(name, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(name, LV_OPA_60, 0);
  lv_obj_set_style_radius(name, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_hor(name, 12, 0);
  lv_obj_set_style_pad_ver(name, 5, 0);
  lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(name, min(cw - 130, textW(tileLabel(*r.def).c_str(), &deck_font_14) + 24));
  lv_obj_set_style_text_color(name, lv_color_white(), 0);  // over the black pill, like other cards
  lv_label_set_text(name, tileLabel(*r.def).c_str());
  lv_obj_align(name, LV_ALIGN_TOP_LEFT, 10, 10);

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
  int w = 0, h = 0;
  uint32_t gen = 0;
  const uint8_t* px = camLatestFrame(w, h, gen);
  if (px && gen != s_cc.gen) {
    // The slot stays ours until the next call hands another one, and LVGL draws
    // this pass before anything can take it back.
    s_cc.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    s_cc.dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    s_cc.dsc.header.w = w;
    s_cc.dsc.header.h = h;
    s_cc.dsc.header.stride = w * 2;
    s_cc.dsc.data_size = (size_t)w * h * 2;
    s_cc.dsc.data = px;
    lv_image_set_src(s_cc.img, &s_cc.dsc);
    showObj(s_cc.img, true);
    s_cc.gen = gen;
    s_cc.live = true;
  }
  const char* msg = nullptr;
  // Stills fallback (#24): while periodic proxy stills are being served, name the mode
  // over the card body instead of the failure label; the still frames render through the
  // dsc/gen path above unchanged. A stream frame sets CAM_LIVE again and hides this.
  if (camStatus() == CAM_STILLS) msg = "Stills mode";
  // Three failed attempts in a row (or an open that could not try at all): name the
  // failure over the card body instead of leaving it blank (#24). A delivered frame
  // clears camStreamFailing() again, so this label disappears by itself.
  else if (s_cc.failed || camStreamFailing()) msg = tx(L_CAM_UNAVAILABLE);
  else if (!s_cc.live) msg = tx(camStatus() == CAM_STALLED ? L_CAM_NO_SIGNAL : L_CONNECTING);
  // Once a frame is on screen it stays: battery cams go quiet for tens of seconds and
  // painting No-signal or Connecting over the last good picture just flashes (#24).
  if (setText(s_cc.status, msg ? msg : "")) showObj(s_cc.status, msg != nullptr);
}

// Tile snapshots: one at a time through the art worker, like media covers.
void snapshotTick() {
  const uint32_t now = millis();
  for (TileRt& r : s_tiles) {
    if (!r.camSnap || !r.def->entity.startsWith("camera.") || !r.def->camera.snapSecs) continue;
    if (r.off || r.page != sh.active) continue;  // only fetch while the tile is on screen (#24 review)
    if (r.camWanted.length()) {
      // The worker always answers; this only guards against a lost result.
      if ((int32_t)(now - r.camAsked) < 15000) continue;
      r.camWanted = "";
    } else if (!r.camNextMs) {  // first pass: spread the tiles' first fetches apart
      r.camNextMs = now + (uint32_t)((&r - s_tiles.data()) % 8) * 700;
      continue;
    } else if ((int32_t)(now - r.camNextMs) < 0) {
      continue;
    }
    const int side = min(lv_obj_get_width(r.obj), lv_obj_get_height(r.obj));
    if (side <= 0) continue;  // not laid out yet
    const int px = constrain(side, 32, BOARD_MEDIA_ART_MAX);
    String url, auth;
    if (!snapshotUrl(*r.def, url, auth)) {
      r.camNextMs = now + 60000;  // HA not up: ask again in a minute
      continue;
    }
    const String id = pictureId(url) + "-" + String(px);  // unique per source and size
    if (!httpArtFetchJpeg(url, id.c_str(), px, auth.length() ? auth.c_str() : nullptr, true)) {
      r.camNextMs = now + 10000;  // the worker is busy (a cover or another still): soon
      continue;
    }
    r.camWanted = id;
    r.camPx = (int16_t)px;
    r.camAsked = now;
    r.camNextMs = now + (uint32_t)r.def->camera.snapSecs * 1000;
  }
}

}  // namespace

bool cameraCardOpen() { return s_cc.tile >= 0 && s_modalCard; }

void openCameraCard(TileRt& r) {
  const int idx = (int)(&r - s_tiles.data());
  if (cameraCardOpen() && s_cc.tile == idx) {
    // Only touches keep the card alive; repeated notices must not extend it (#24).
    return;
  }
  CamSource src;
  String err;
  // A camera tile streams through Home Assistant: when the link is down there is nothing
  // to stream, so open straight into the failure state instead of a blank card (#24).
  const bool haDown = haLink() != HA_CONNECTED || !haBaseUrl().length();
  const bool canStream = cameraSource(*r.def, src, err) && !haDown;
  closeModal();
  cleanPage();
  s_cc = CameraCard();
  s_cc.tile = idx;
  const int cw = logicalW(), ch = logicalH();
  build(r, cw, ch);
  s_cc.lastAct = max(millis(), touchLastActivity());
  if (canStream) {
    if (!camStart(src, cw, ch, r.def->camera.fps)) deckToastShow(tx(L_T_BUSY), 1500);
  } else {
    // No endpoint or HA down: show the label at once and try nothing (#24).
    s_cc.failed = true;
  }
  setModalOpen(true);
}

void cameraCardClose() {
  if (s_cc.tile < 0) return;
  if (s_modalCard) lv_image_set_src(s_cc.img, nullptr);  // camStop voids its frame
  camStop();
  s_cc = CameraCard();
}

// The loop: card frames and the tiles' snapshot schedule.
void cameraTick() {
  const bool awake = getScreenState() == SCREEN_DECK && !manualDisplayOff() && !idleSleepActive();
  if (s_cc.tile >= 0 && !cameraCardOpen()) cameraCardClose();  // another card replaced it
  // The feed must not keep fetching while the panel sleeps (#24).
  if (cameraCardOpen() && !awake) closeModal();
  if (cameraCardOpen()) {
    cardFrameTick();
    // No touch for a while closes the card by itself; touching keeps it open (#24).
    if ((int32_t)(millis() - max(s_cc.lastAct, touchLastActivity())) >= (int32_t)CAM_IDLE_CLOSE_MS)
      closeModal();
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
    if (art && art->px == r.camPx) {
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
