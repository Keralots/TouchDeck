// Notifications from REST or MQTT (#15): a banner over the live page, or the
// whole screen. One at a time; the rest wait in a short queue.
#include "deck_ui_int.h"
#include "audio.h"
#include "audio_say.h"
#include <Preferences.h>

namespace deckui {

uint8_t s_notifyLook = NOTIFY_BANNER;  // NVS "deckui"/"ntfLook": the look a message does not name

namespace {
struct Notice {
  String id, title, message, icon;  // the key: id, or the title when it has no id
  String camera;                    // a camera.* entity or the id of its tile: the live card is the popup (#24)
  uint32_t color = 0x7DB5FF;
  int32_t timeoutS = -1;  // -1 = the look's default, 0 = until tapped
  uint32_t leftMs = 0;    // set when it was taken down early: the time it had left
  uint8_t look = NOTIFY_BANNER;
};
constexpr size_t QUEUE_MAX = 5;
constexpr int32_t BANNER_DEFAULT_S = 15;
constexpr int32_t CAMERA_DEFAULT_S = 30;
constexpr uint32_t SLIDE_MS = 260;
constexpr uint32_t GAP_MS = 400;  // between two notices, so the second reads as new

std::vector<Notice> s_queue;  // [0] is on screen while s_open
bool s_open = false;
bool s_replacing = false;
bool s_headShown = false;  // s_queue[0] has been on screen
bool s_cam = false;        // the open notice is a live camera card (#24)
int s_shown = 0;  // already shown in this run, for "2 of 3"
// Elapsed-time checks only, so they hold across the millis() wrap.
uint32_t s_shownMs = 0, s_holdMs = 0;  // s_holdMs 0 = until tapped
uint32_t s_touchSeen = 0;              // touchLastActivity() when it was last looked at
uint32_t s_closedMs = 0, s_gapMs = 0;
lv_obj_t* s_banner = nullptr;
lv_obj_t* s_bannerOut = nullptr;  // sliding away, deleted by its animation
lv_obj_t* s_full = nullptr;  // s_modalCard while it is up
lv_obj_t* s_fullCol = nullptr;   // icon, title and message: rebuilt by an update
lv_obj_t* s_fullLine = nullptr;  // the full screen's time line
lv_obj_t* s_clock = nullptr;
lv_obj_t* s_countLbl = nullptr;  // "2 of 3": the banner's corner, or the full screen's footer
int s_clockMin = -1;

void finish() {
  s_open = false;
  s_holdMs = 0;
  if (!s_replacing && !s_queue.empty()) {
    s_queue.erase(s_queue.begin());
    s_headShown = false;
    s_shown = s_queue.empty() ? 0 : s_shown + 1;
  }
  s_closedMs = millis();
  s_gapMs = s_replacing ? 0 : GAP_MS;
}

void setY(void* obj, int32_t v) { lv_obj_set_y((lv_obj_t*)obj, v); }
void setW(void* obj, int32_t v) { lv_obj_set_width((lv_obj_t*)obj, v); }
void deleteDone(lv_anim_t* a) {
  if (a->var == s_bannerOut) s_bannerOut = nullptr;
  lv_obj_delete((lv_obj_t*)a->var);
}

void dropBannerOut() {
  if (!s_bannerOut) return;
  lv_anim_delete(s_bannerOut, nullptr);
  lv_obj_delete(s_bannerOut);
  s_bannerOut = nullptr;
}

void closeBanner(bool slide) {
  lv_obj_t* b = s_banner;
  s_banner = nullptr;
  s_countLbl = nullptr;
  if (!b) return;
  lv_anim_delete(b, nullptr);
  if (!slide) {
    lv_obj_delete(b);
    return;
  }
  dropBannerOut();
  s_bannerOut = b;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, b);
  lv_anim_set_exec_cb(&a, setY);
  lv_anim_set_values(&a, lv_obj_get_y(b), -lv_obj_get_height(b) - 8);
  lv_anim_set_duration(&a, SLIDE_MS);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
  lv_anim_set_completed_cb(&a, deleteDone);
  lv_anim_start(&a);
}

void closeOpen(bool slide) {
  if (!s_open) return;
  if (s_full || s_cam) {
    closeModal();  // notifyClosed() finishes it
    return;
  }
  closeBanner(slide);
  finish();
}

// A camera notice that shows as text (a PIN, or it came to a dark screen) opens its camera.
void onTap(lv_event_t*) {
  const String cam = s_open && !s_queue.empty() && !s_ed.root ? s_queue.front().camera : String();
  closeOpen(true);
  if (cam.length()) cameraOpenAsk(cam);
}

// The colour as a tinted disc with the icon in it; "!" without the icon fonts.
// px: the banner takes the tile icon size, so it opens no new font size.
lv_obj_t* iconChip(lv_obj_t* parent, const Notice& n, int d, int px) {
  lv_obj_t* chip = lv_obj_create(parent);
  lv_obj_remove_style_all(chip);
  lv_obj_set_size(chip, d, d);
  lv_obj_set_style_radius(chip, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(chip, lv_color_hex(n.color), 0);
  lv_obj_set_style_bg_opa(chip, LV_OPA_20, 0);
  lv_obj_remove_flag(chip, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_t* l = lv_label_create(chip);
  const uint32_t cp = iconCodepoint(n.icon.length() ? n.icon : String("bell"));
  const lv_font_t* f = cp ? iconFont(px, cp) : nullptr;
  if (f) {
    char u[5];
    iconUtf8(cp, u);
    lv_label_set_text(l, u);
    lv_obj_set_style_text_font(l, f, 0);
  } else {
    lv_label_set_text(l, "!");
    lv_obj_set_style_text_font(l, d >= 64 ? &deck_font_28 : &deck_font_20, 0);
  }
  lv_obj_set_style_text_color(l, lv_color_hex(n.color), 0);
  lv_obj_center(l);
  return chip;
}

// The time the notice on screen has left; 0 = until tapped.
uint32_t heldLeftMs() {
  if (!s_holdMs) return 0;
  const uint32_t used = millis() - s_shownMs;
  return used >= s_holdMs ? 1 : s_holdMs - used;
}

// The timeout as a line that runs down along the bottom; an update redraws it as short as the time left.
lv_obj_t* timeLine(lv_obj_t* parent, const Notice& n, int x, int y, int w) {
  const uint32_t ms = heldLeftMs();
  if (!ms) return nullptr;
  const int w0 = (int)((uint64_t)w * ms / s_holdMs);
  lv_obj_t* line = lv_obj_create(parent);
  lv_obj_remove_style_all(line);
  lv_obj_add_flag(line, (lv_obj_flag_t)(LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING));
  lv_obj_remove_flag(line, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_pos(line, x, y);
  lv_obj_set_size(line, w0, 3);
  lv_obj_set_style_radius(line, 2, 0);
  lv_obj_set_style_bg_color(line, lv_color_hex(n.color), 0);
  lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, line);
  lv_anim_set_exec_cb(&a, setW);
  lv_anim_set_values(&a, w0, 0);
  lv_anim_set_duration(&a, ms);
  lv_anim_start(&a);
  return line;
}

// Also after the queue grows while one is up.
void countText() {
  if (!s_countLbl) return;
  const int total = s_shown + (int)s_queue.size();
  String text;
  if (total > 1) {
    char buf[32];
    snprintf(buf, sizeof(buf), tx(L_NT_COUNT), s_shown + 1, total);
    text = buf;
  }
  if (s_full) text += String(text.length() ? "  \xE2\x80\xA2  " : "") + tx(L_NT_TAP_CLOSE);
  lv_label_set_text(s_countLbl, text.c_str());
}

constexpr int BANNER_Y = 8;

// Icon, text, count and time line; an update rebuilds them in the same banner,
// so a finger already on it still closes it.
void bannerContent(lv_obj_t* b, const Notice& n) {
  iconChip(b, n, 40, 20);
  lv_obj_t* col = lv_obj_create(b);
  lv_obj_remove_style_all(col);
  lv_obj_remove_flag(col, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_set_flex_grow(col, 1);
  lv_obj_set_height(col, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(col, 2, 0);
  const String head = n.title.length() ? n.title : n.message;
  lv_obj_t* t = lv_label_create(col);
  lv_label_set_text(t, head.c_str());
  lv_obj_set_style_text_font(t, &deck_font_20, 0);
  lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(t, lv_pct(100));
  const String sub = n.title.length() ? n.message : String();
  if (sub.length()) {
    lv_obj_t* m = lv_label_create(col);
    lv_label_set_text(m, sub.c_str());
    lv_obj_set_style_text_color(m, lv_color_hex(C_DIM), 0);
    lv_label_set_long_mode(m, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(m, lv_pct(100));
  }
  s_countLbl = lv_label_create(b);
  lv_obj_add_flag(s_countLbl, (lv_obj_flag_t)(LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING));
  lv_obj_set_style_text_font(s_countLbl, &deck_font_12, 0);
  lv_obj_set_style_text_color(s_countLbl, lv_color_hex(C_DIM), 0);
  lv_obj_align(s_countLbl, LV_ALIGN_TOP_RIGHT, 0, -4);
  countText();
  lv_obj_update_layout(b);
  timeLine(b, n, 18 - 12, lv_obj_get_height(b) - 12 - 3 - 3, lv_obj_get_width(b) - 2 * 18);
}

void showBanner(const Notice& n) {
  const int w = logicalW();
  const int bw = std::min(w - 16, 560);
  lv_obj_t* b = lv_obj_create(lv_layer_top());
  s_banner = b;
  lv_obj_remove_style_all(b);
  lv_obj_set_width(b, bw);
  lv_obj_set_height(b, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(b, lv_color_hex(C_PANEL), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(b, 18, 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_style_border_color(b, lv_color_hex(C_TILE_LINE), 0);
  lv_obj_set_style_text_color(b, lv_color_hex(C_TEXT), 0);
  lv_obj_set_style_pad_all(b, 12, 0);
  lv_obj_set_style_pad_bottom(b, 14, 0);
  lv_obj_set_style_pad_column(b, 12, 0);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(b, onTap, LV_EVENT_CLICKED, nullptr);
  bannerContent(b, n);
  const int y0 = -lv_obj_get_height(b) - 8;
  lv_obj_set_pos(b, (w - bw) / 2, y0);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, b);
  lv_anim_set_exec_cb(&a, setY);
  lv_anim_set_values(&a, y0, BANNER_Y);
  lv_anim_set_duration(&a, SLIDE_MS);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_start(&a);
}

void clockText() {
  const time_t epoch = time(nullptr);
  if (!s_clock || epoch < 1609459200) return;
  struct tm lt;
  localtime_r(&epoch, &lt);
  const int minute = lt.tm_hour * 60 + lt.tm_min;
  if (minute == s_clockMin) return;
  s_clockMin = minute;
  char buf[12];
  if (netSettings.use24h) snprintf(buf, sizeof(buf), "%02d:%02d", lt.tm_hour, lt.tm_min);
  else snprintf(buf, sizeof(buf), "%d:%02d %s", (lt.tm_hour + 11) % 12 + 1, lt.tm_min, lt.tm_hour < 12 ? "AM" : "PM");
  lv_label_set_text(s_clock, buf);
}

void fullContent(lv_obj_t* c, const Notice& n) {
  const int w = logicalW(), s = std::min(w, logicalH());
  lv_obj_t* col = lv_obj_create(c);
  s_fullCol = col;
  lv_obj_remove_style_all(col);
  lv_obj_remove_flag(col, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_set_size(col, w - 40, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(col, 12, 0);
  iconChip(col, n, s * 30 / 100, s * 30 / 100 * 55 / 100);
  if (n.title.length()) {
    String up = n.title;
    up.toUpperCase();  // ASCII only; other letters stay as they are
    lv_obj_t* t = lv_label_create(col);
    lv_label_set_text(t, up.c_str());
    lv_obj_set_style_text_font(t, &deck_font_20, 0);
    lv_obj_set_style_text_color(t, lv_color_hex(C_DIM), 0);
    lv_obj_set_style_text_letter_space(t, 2, 0);
    lv_obj_set_style_margin_top(t, 4, 0);
  }
  if (n.message.length()) {
    lv_obj_t* m = lv_label_create(col);
    lv_label_set_text(m, n.message.c_str());
    lv_obj_set_style_text_font(m, &deck_font_28, 0);
    lv_obj_set_style_text_align(m, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(m, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(m, lv_pct(100));
  }
  lv_obj_align(col, LV_ALIGN_CENTER, 0, 0);
}

// Built as a card: the page under it stops drawing and swiping, like a detail card.
void showFull(const Notice& n) {
  hidePanelNow();
  closeModal();
  cleanPage();
  const int w = logicalW(), h = logicalH();
  s_modalScrim = makeScrim(true);
  lv_obj_t* c = lv_obj_create(lv_layer_top());
  s_modalCard = s_full = c;
  lv_obj_remove_style_all(c);
  lv_obj_set_size(c, w, h);
  lv_obj_set_pos(c, 0, 0);
  lv_obj_set_style_bg_color(c, lv_color_hex(C_BG), 0);
  lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(c, lv_color_hex(C_TEXT), 0);
  lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(c, onTap, LV_EVENT_CLICKED, nullptr);

  s_clock = lv_label_create(c);
  s_clockMin = -1;
  lv_label_set_text(s_clock, "");
  lv_obj_set_style_text_font(s_clock, &deck_font_20, 0);
  lv_obj_set_style_text_color(s_clock, lv_color_hex(C_DIM), 0);
  lv_obj_align(s_clock, LV_ALIGN_TOP_MID, 0, 14);
  clockText();
  fullContent(c, n);

  s_countLbl = lv_label_create(c);
  lv_obj_set_style_text_color(s_countLbl, lv_color_hex(C_DIM), 0);
  lv_obj_align(s_countLbl, LV_ALIGN_BOTTOM_MID, 0, -16);
  countText();
  s_fullLine = timeLine(c, n, 0, h - 3, w);
  setModalOpen(true);
}

String cameraText(const Notice& n) {
  return n.title.length() && n.message.length() ? n.title + "  \xE2\x80\xA2  " + n.message : n.title + n.message;
}

// Not past a tile's PIN and not on a dark screen: those show the text.
bool showCamera(const Notice& n) {
  CameraPick c;
  if (!cameraAwake() || !cameraFind(n.camera, c) || c.pinned) return false;
  hidePanelNow();
  openCamera(c, cameraText(n), true);
  return s_cam = true;
}

void show(const Notice& n) {
  const bool cam = showCamera(n);
  const int32_t secs = n.timeoutS >= 0          ? n.timeoutS
                       : cam                    ? CAMERA_DEFAULT_S
                       : n.look == NOTIFY_FULL ? 0
                                                : BANNER_DEFAULT_S;
  const uint32_t ms = n.leftMs ? n.leftMs : (uint32_t)secs * 1000;
  s_headShown = true;
  s_shownMs = millis();
  s_touchSeen = touchLastActivity();
  s_holdMs = ms;
  if (!cam) {
    if (n.look == NOTIFY_FULL) showFull(n);
    else showBanner(n);
  }
  s_open = true;
}

// An update of the notice on screen, same look: new text in place, no slide.
// restartMs: a timeout the update named; -1 keeps the running time.
void updateOpen(const Notice& n, int64_t restartMs) {
  if (restartMs >= 0) {
    s_shownMs = millis();
    s_holdMs = (uint32_t)restartMs;
  }
  if (s_cam) {
    cameraCardText(cameraText(n));
  } else if (s_full) {
    lv_obj_delete(s_fullCol);
    fullContent(s_full, n);
    if (s_fullLine) lv_obj_delete(s_fullLine);
    s_fullLine = timeLine(s_full, n, 0, logicalH() - 3, logicalW());
  } else if (s_banner) {
    lv_obj_clean(s_banner);  // a slide-in still running carries on
    bannerContent(s_banner, n);
  }
  countText();
}

void dismissAt(size_t i) {
  if (i == 0 && s_open) {
    closeOpen(true);
    return;
  }
  const bool wasShown = i == 0 && s_headShown;
  s_queue.erase(s_queue.begin() + i);
  if (i == 0) s_headShown = false;
  if (s_queue.empty()) s_shown = 0;
  else if (wasShown) s_shown++;
  countText();
}

// Without an id, a second ring of one camera is the same notice whatever its text says.
int findNotice(const String& id, const String& title, const String& camera) {
  for (size_t i = 0; i < s_queue.size(); i++) {
    const Notice& q = s_queue[i];
    if (id.length() ? q.id == id
                    : !q.id.length() && ((title.length() && q.title == title) || (camera.length() && q.camera == camera)))
      return (int)i;
  }
  return -1;
}
}  // namespace

// The pages, the icon fonts or the screen go away (rebuild, icon pack, photo
// frame): drop what is drawn now; the notice on screen stays first in the queue.
void notifyTeardown() {
  dropBannerOut();
  if (!s_open) return;
  if (s_holdMs && !s_queue.empty()) {
    const uint32_t used = millis() - s_shownMs;
    s_queue[0].leftMs = used >= s_holdMs ? 1 : s_holdMs - used;
  }
  s_replacing = true;
  closeOpen(false);
  s_replacing = false;
}

// A card takes its picture of the page without the banner (#15 review).
void notifyHideBanner(bool hide) {
  for (lv_obj_t* b : {s_banner, s_bannerOut}) {
    if (!b) continue;
    if (hide) lv_obj_add_flag(b, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(b, LV_OBJ_FLAG_HIDDEN);
  }
}

bool notifyBannerShown() { return s_banner || s_bannerOut; }

bool notifyFullOpen() { return s_full || s_cam; }

// From closeModal, whoever closed it.
void notifyClosed() {
  if (!s_full && !s_cam) return;
  s_cam = false;
  s_full = s_fullCol = s_fullLine = nullptr;
  s_clock = s_countLbl = nullptr;
  finish();
}

void notifyTick() {
  const uint32_t now = millis();
  if (s_open) {
    // Touching a camera card gives it its whole time again.
    const uint32_t touch = touchLastActivity();
    if (touch != s_touchSeen) {
      s_touchSeen = touch;
      if (s_cam) s_shownMs = now;
    }
    if (s_holdMs && (int32_t)(now - s_shownMs) >= (int32_t)s_holdMs) closeOpen(true);
    else clockText();
    // Above a card or the editor opened after it, so it can still be tapped away.
    lv_obj_t* top = lv_layer_top();
    if (s_banner && lv_obj_get_index(s_banner) != (int32_t)lv_obj_get_child_count(top) - 1) lv_obj_move_foreground(s_banner);
    return;
  }
  if (s_queue.empty() || now - s_closedMs < s_gapMs) return;
  if (getScreenState() != SCREEN_DECK || compMode() != COMP_NONE || touchIsDown() || frameLive()) return;
  if ((s_queue.front().look == NOTIFY_FULL || s_queue.front().camera.length()) && s_ed.root) return;  // waits for the editor to close
  show(s_queue.front());
  s_queue.front().leftMs = 0;  // used; a later teardown measures it again
}

}  // namespace deckui

bool deckNotify(JsonVariantConst in, String& err) {
  using namespace deckui;
  if (!in.is<JsonObjectConst>()) {
    err = "Expected a JSON object";
    return false;
  }
  const String id = in["id"] | "";
  if (id.length() > 64) {
    err = "id is too long";
    return false;
  }
  const String title = fontSafeText(in["title"] | "");
  const String message = fontSafeText(in["message"] | "");
  const String icon = in["icon"] | "";
  if (icon.length() > 64) {
    err = "icon is too long";
    return false;
  }
  const String camera = in["camera"] | "";
  if ((!in["camera"].isNull() && !in["camera"].is<const char*>()) || camera.length() > 128) {
    err = "camera must be a camera entity or the id of its tile";
    return false;
  }
  const char* colorText = in["color"] | "";
  uint32_t color = 0;
  if ((!in["color"].isNull() && !in["color"].is<const char*>()) || (colorText[0] && !deckParseColor(colorText, color))) {
    err = "color must be #RRGGBB";
    return false;
  }
  int32_t timeoutS = -1;  // -1 also from the message: a template that always sends the field
  if (!in["timeout"].isNull()) {
    timeoutS = in["timeout"] | -2;
    if (!in["timeout"].is<int>() || timeoutS < -1 || timeoutS > 86400) {
      err = "timeout must be -1 (default), 0 (until tapped) or up to 86400 seconds";
      return false;
    }
  }
  const char* lookText = in["look"] | "";
  int look = -1;
  if (!strcmp(lookText, "banner")) look = NOTIFY_BANNER;
  else if (!strcmp(lookText, "full")) look = NOTIFY_FULL;
  else if (lookText[0]) {
    err = "look must be banner or full";
    return false;
  }
  const String sound = in["sound"] | "";
  if ((!in["sound"].isNull() && !in["sound"].is<const char*>()) || (sound.length() && !audioNotifyCheck(sound, err))) {
    if (!err.length()) err = "sound must be a name";
    return false;
  }
  const String say = in["say"] | "";
  if ((!in["say"].isNull() && !in["say"].is<const char*>()) || say.length() > AUDIO_SAY_MAX) {
    err = "say must be text up to " + String(AUDIO_SAY_MAX) + " bytes";
    return false;
  }
  if (say.length() && !deck::haHasToken()) {
    err = "say needs the Home Assistant connection";
    return false;
  }
  int vol = -1;  // -1 also from the message: a template that always sends the field
  if (!in["volume"].isNull()) {
    vol = in["volume"] | -2;
    if (!in["volume"].is<int>() || vol < -1 || vol > 100) {
      err = "volume must be -1 (the speaker volume) or 0 to 100";
      return false;
    }
  }
  if (vol < 0) vol = audioSettings.volume;
  // Plays on arrival, also for a notice that waits; an update stays silent.
  // False only when the speech could not be queued.
  auto play = [&] {
    if (!audioNotifyAllowed() || !vol) return true;
    if (sound.length()) audioNotifySound(sound, (uint8_t)vol);
    return !say.length() || audioSay(say, (uint8_t)vol, err);
  };

  // Expired but not yet closed by notifyTick: close it, so an update shows as new.
  if (s_open && s_holdMs && millis() - s_shownMs >= s_holdMs) closeOpen(true);
  const int at = findNotice(id, title, camera);
  if (in["dismiss"] | false) {
    if (!id.length() && !title.length() && !camera.length()) {
      err = "dismiss needs the id or the title";
      return false;
    }
    if (at >= 0) dismissAt(at);
    return true;
  }
  // An update only: a notification already closed stays closed (#15).
  if (at < 0 && (in["update"] | false)) return true;

  // The same id (or title, without an id) updates it: empty or missing fields keep their value.
  Notice n;
  if (at >= 0) n = s_queue[at];
  else n.look = s_notifyLook;
  n.id = id;
  if (title.length()) n.title = title;
  if (message.length()) n.message = message;
  if (icon.length()) n.icon = icon;
  if (camera.length()) n.camera = camera;
  if (colorText[0]) n.color = color;
  if (timeoutS >= 0) n.timeoutS = timeoutS;
  if (look >= 0) n.look = look;
  CameraPick pick;
  if (!n.title.length() && !n.message.length() && cameraFind(n.camera, pick)) n.title = pick.label;
  if (!n.title.length() && !n.message.length()) {
    if (sound.length() || say.length()) {  // sound only, nothing on screen
      return play();
    }
    err = camera.length() ? "no such camera" : "A title, a message, a camera, a sound or say is needed";
    return false;
  }
  if (at < 0) play();  // a refused line leaves the notice; say_error has the reason
  // An update only wakes the screen when it asks: a live value must not keep it lit.
  if (in["wake"] | (at < 0)) deckPresenceWake();

  if (at >= 0) {
    const bool onScreen = at == 0 && s_open;
    const bool lookChanged = n.camera != s_queue[at].camera || (n.look != s_queue[at].look && !(onScreen && s_cam));
    if (timeoutS >= 0 || (lookChanged && n.timeoutS < 0)) n.leftMs = 0;
    else if (onScreen) n.leftMs = heldLeftMs();
    s_queue[at] = n;
    if (!onScreen) return true;
    if (lookChanged) {
      s_replacing = true;
      closeOpen(false);
      s_replacing = false;
    } else {
      const bool again = s_cam && !(in["update"] | false);  // it rang again: its time starts over
      updateOpen(n, timeoutS >= 0 ? (int64_t)timeoutS * 1000 : again ? (int64_t)s_holdMs : -1);
    }
    return true;
  }

  if (s_queue.size() >= QUEUE_MAX) s_queue.erase(s_queue.begin() + (s_headShown ? 1 : 0));
  s_queue.push_back(n);
  countText();
  return true;
}

void deckSetNotifyLook(uint8_t look) {
  using namespace deckui;
  if (look > NOTIFY_FULL || look == s_notifyLook) return;
  s_notifyLook = look;
  Preferences prefs;
  if (prefs.begin("deckui", false)) {
    prefs.putUChar("ntfLook", look);
    prefs.end();
  }
}

uint8_t deckNotifyLook() { return deckui::s_notifyLook; }
