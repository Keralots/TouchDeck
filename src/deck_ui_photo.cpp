// Deck UI: photo tiles, one chosen picture or a slideshow from the galleries, with an
// optional caption. The shade under the caption is part of the scaled picture.
#include "deck_ui_int.h"
#include "deck_photo.h"

#include <algorithm>

namespace deckui {
namespace {

constexpr uint32_t PHOTO_TICK_MS = 200;
constexpr uint32_t PHOTO_RETRY_MS = 30000;  // a picture that did not load
constexpr uint32_t PHOTO_SKIP_MS = 3000;    // a slideshow moves on instead
constexpr uint32_t PHOTO_EMPTY_MS = 5000;   // an empty gallery is looked at again
constexpr uint32_t PHOTO_REST_MS = 300000;  // after PHOTO_FAILS in a row
constexpr uint8_t PHOTO_FAILS = 4;

// What a tile shows, kept by page and tile id so a page rebuild finds its picture ready.
struct PhotoState {
  String key;
  bool slides = false;
  bool portrait = false;       // gallery the slideshow picture is from
  String want;                 // the path the tile asks for now
  String name;                 // slideshow: the picture wanted now
  uint8_t source = 0;          // slideshow: the gallery it was picked from
  WallVector<uint64_t> seen;   // shuffle: shown in this round
  bool next = false;           // a tap asked for another one
  std::shared_ptr<MediaArt> art;
  String artPath;              // what art was made from
  PhotoLook artLook;
  uint32_t onMs = 0;           // how long art has been on a lit screen
  uint32_t retryMs = 0;        // no load before this, 0 = any time
  String failed;               // the path that did not load
  uint8_t fails = 0;           // in a row
  bool noMemory = false;       // why the last one did
  bool roomMade = false;       // page images were freed since the page came up or a picture loaded
  bool live = false;           // a tile uses it (prune mark)
  bool visible = false;        // on the page shown, as of the last tick

  void fail(uint32_t now, const String& path) {
    failed = path;
    next = slides;
    if (fails < PHOTO_FAILS) fails++;
    retryMs = (now + (fails >= PHOTO_FAILS ? PHOTO_REST_MS : slides ? PHOTO_SKIP_MS : PHOTO_RETRY_MS)) | 1;
  }
  void drop() {
    art.reset();
    artPath = "";
  }
};
std::vector<std::unique_ptr<PhotoState>> s_photos;

struct Loading {
  String key, path;
  PhotoLook look;
} s_loading;

String keyOf(const TileRt& r) {
  return (s_pages[r.page].def ? s_pages[r.page].def->id : String()) + "/" + r.def->id;
}

PhotoState* findPhoto(const String& key) {
  for (auto& p : s_photos)
    if (p->key == key) return p.get();
  return nullptr;
}

const lv_font_t* captionFont(const TileDef& d, int w) {
  static const lv_font_t* const kFonts[] = {&deck_font_14, &deck_font_20, &deck_font_28};
  int i = d.captionSize;
  while (i > 0 && textW(d.label.c_str(), kFonts[i]) > w) i--;
  return kFonts[i];
}

int fontH(lv_obj_t* label) { return lineH(lv_obj_get_style_text_font(label, LV_PART_MAIN)); }

// The caption with the values under it.
int textBlockH(const TileRt& r) {
  return (r.def->label.length() ? fontH(r.name) : 0) +
         (r.photoVals && !lv_obj_has_flag(r.photoVals, LV_OBJ_FLAG_HIDDEN) ? fontH(r.photoVals) : 0);
}

PhotoLook lookOf(const TileRt& r) {
  PhotoLook k;
  k.w = lv_obj_get_width(r.obj);
  k.h = lv_obj_get_height(r.obj);
  k.focusX = r.def->focusX;
  k.focusY = r.def->focusY;
  if (r.def->label.length() || r.photoVals) {
    const CaptionPos at = r.def->captionPos;
    k.shade = at == CAP_CENTER ? SHADE_ALL : at == CAP_TOP_LEFT || at == CAP_TOP ? SHADE_TOP : SHADE_BOTTOM;
    if (k.shade != SHADE_ALL)
      k.shadeH = min((int)k.h, textBlockH(r) * 2 + 18);
  }
  return k;
}

void showArt(TileRt& r, const PhotoState& p) {
  if (r.photoArt == p.art) return;
  lv_image_set_src(r.photo, p.art ? &p.art->dsc : nullptr);
  r.photoArt = p.art;
  showObj(r.photo, (bool)p.art);
  showObj(r.photoHint, !p.art);
  markPageStale(r.page);
}

// Why there is no picture; nothing while one loads.
void showNote(TileRt& r, const PhotoState& p) {
  const bool none = !p.art && (!p.want.length() || p.fails);
  const bool changed = setText(r.photoNote, none ? tx(p.slides && !p.fails ? L_PHOTO_EMPTY : p.noMemory ? L_PHOTO_MEMORY : L_PHOTO_NONE) : "");
  if (changed) markPageStale(r.page);
}

// Slideshow: the picture after p.name, or a random one not shown in this round.
void pickNext(PhotoState& p, const TileDef& d, bool portrait) {
  const WallFiles files = wallSourceFiles(portrait, d.photoSource, false);
  p.next = false;
  p.portrait = portrait;
  p.source = d.photoSource;
  if (files.empty()) {
    p.name = "";
    p.fails = 0;
    p.retryMs = (millis() + PHOTO_EMPTY_MS) | 1;
    return;
  }
  size_t index = 0;
  if (d.photoShuffle && files.size() > 1) {
    WallVector<size_t> choices;
    for (int round = 0; round < 2 && choices.empty(); round++) {
      if (round) p.seen.clear();
      for (size_t i = 0; i < files.size(); i++)
        if (files[i].name() != p.name && std::find(p.seen.begin(), p.seen.end(), files[i].id) == p.seen.end())
          choices.push_back(i);
    }
    index = choices[esp_random() % choices.size()];
    p.seen.push_back(files[index].id);
  } else {
    for (size_t i = 0; i < files.size(); i++)
      if (files[i].name() > p.name) {
        index = i;
        break;
      }
  }
  p.name = files[index].name();
}

String wantedPath(PhotoState& p, const TileDef& d) {
  if (!d.photoSlides) return d.photo.length() ? String(photoDir()) + "/" + d.photo : String();
  return p.name.length() ? wallGalleryPath(p.portrait, p.name) : String();
}

void takeLoaded(uint32_t now) {
  uint16_t* pixels = nullptr;
  bool noMemory = false;
  if (!photoLoadTake(pixels, noMemory)) return;
  PhotoState* p = findPhoto(s_loading.key);
  if (!p || !s_loading.path.length() || p->want != s_loading.path) {  // the tile is gone or shows another picture by now
    heap_caps_free(pixels);
    return;
  }
  p->noMemory = noMemory;
  if (!pixels && noMemory && p->visible && !p->roomMade && !frameActive()) {
    // The other pages' images are only there for smooth swipes; this tick loads again.
    p->roomMade = true;
    stopGestures();
    freePageImages();
    return;
  }
  if (!pixels) {
    p->fail(now, s_loading.path);  // a slideshow moves on: the file may be gone from the gallery
    return;
  }
  p->roomMade = false;
  auto art = std::make_shared<MediaArt>();
  art->px = s_loading.look.w;
  art->pixels = (uint8_t*)pixels;
  art->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  art->dsc.header.cf = LV_COLOR_FORMAT_RGB565;
  art->dsc.header.w = s_loading.look.w;
  art->dsc.header.h = s_loading.look.h;
  art->dsc.header.stride = s_loading.look.w * 2;
  art->dsc.data_size = (size_t)s_loading.look.w * s_loading.look.h * 2;
  art->dsc.data = art->pixels;
  p->art = art;
  p->artPath = s_loading.path;
  p->artLook = s_loading.look;
  p->onMs = 0;
  p->retryMs = 0;
  p->fails = 0;
}

}  // namespace

void makePhotoContent(TileRt& r, lv_obj_t* t) {
  lv_obj_set_style_clip_corner(t, true, 0);
  r.photo = lv_image_create(t);
  lv_obj_remove_flag(r.photo, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(r.photo, LV_OBJ_FLAG_FLOATING);
  lv_obj_center(r.photo);
  showObj(r.photo, false);
  r.photoHint = lv_label_create(t);  // until there is a picture
  mediaGlyph(r.photoHint, "image", LV_SYMBOL_IMAGE, 32);
  lv_obj_set_style_text_opa(r.photoHint, LV_OPA_60, 0);
  lv_obj_center(r.photoHint);
  r.photoNote = lv_label_create(t);
  setFont(r.photoNote, &deck_font_14);
  lv_label_set_text(r.photoNote, "");
  lv_label_set_long_mode(r.photoNote, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_text_align(r.photoNote, LV_TEXT_ALIGN_CENTER, 0);
  r.name = lv_label_create(t);
  lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_DOTS);
  const lv_color_t text = r.def->hasTextColor ? lv_color_hex(r.def->textColor) : lv_color_white();
  lv_obj_set_style_text_color(r.name, text, 0);
  if (!r.def->readings.empty()) {
    r.photoVals = lv_label_create(t);
    lv_label_set_long_mode(r.photoVals, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_color(r.photoVals, text, 0);
    lv_label_set_text(r.photoVals, "");
  }
  lv_label_set_text(r.name, r.def->label.c_str());
  showObj(r.name, r.def->label.length() > 0);
}

void fitPhoto(TileRt& r, int cw, int ch) {
  const lv_font_t* f = captionFont(*r.def, cw);
  const CaptionPos at = r.def->captionPos;
  const lv_text_align_t side = at == CAP_BOTTOM_LEFT || at == CAP_TOP_LEFT ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER;
  static const lv_font_t* const kSmaller[] = {&deck_font_28, &deck_font_20, &deck_font_14, &deck_font_12};
  size_t i = 0;
  while (kSmaller[i] != f) i++;
  if (r.photoVals) setFont(r.photoVals, r.def->captionSize == 2 && f != &deck_font_14 ? &deck_font_20 : &deck_font_14);
  setFont(r.name, f);
  if (r.photoVals) showObj(r.photoVals, true);
  // A low tile: smaller letters first, then no values.
  while (textBlockH(r) > ch && i + 1 < LV_ARRAYLEN(kSmaller)) {
    setFont(r.name, kSmaller[++i]);
    if (r.photoVals && i >= 2) setFont(r.photoVals, &deck_font_12);
  }
  const bool named = r.def->label.length() > 0;
  const bool vals = r.photoVals && (!named || textBlockH(r) <= ch);
  const int block = (named ? fontH(r.name) : 0) + (vals ? fontH(r.photoVals) : 0);
  const bool top = at == CAP_TOP_LEFT || at == CAP_TOP, mid = at == CAP_CENTER;
  // Lower than one line: centred, so it runs into the tile's padding on both sides.
  int y = mid || block > ch ? (ch - block) / 2 : top ? 0 : ch - block;
  if (r.photoVals) showObj(r.photoVals, vals);
  for (lv_obj_t* l : {r.name, r.photoVals}) {
    if (!l || (l == r.name ? !named : !vals)) continue;
    lv_obj_set_size(l, cw, fontH(l));
    lv_obj_set_style_text_align(l, side, 0);
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, 0, y);
    y += fontH(l);
  }
  // Without a picture: the glyph and the note in the room the caption leaves.
  const int from = mid || !top ? 0 : block, room = mid ? (ch - block) / 2 : ch - block;
  const int glyphH = 32, noteH = lineH(&deck_font_14);
  const bool note = room >= glyphH + noteH && cw >= 80;
  const int gy = from + (room - glyphH - (note ? noteH : 0)) / 2;
  lv_obj_set_style_text_opa(r.photoHint, room >= glyphH ? LV_OPA_60 : LV_OPA_TRANSP, 0);
  lv_obj_align(r.photoHint, LV_ALIGN_TOP_MID, 0, gy);
  showObj(r.photoNote, note);
  lv_obj_set_size(r.photoNote, cw, noteH);
  lv_obj_align(r.photoNote, LV_ALIGN_TOP_LEFT, 0, gy + glyphH);
}

void photoReadings(TileRt& r) {
  String text;
  for (const String& id : r.def->readings) {
    HaEntity e;
    if (!haGetEntity(id, e) || !e.known || e.state == "unavailable" || e.state == "unknown") continue;
    if (text.length()) text += " \xE2\x80\xA2 ";
    text += prettyState(entityDomain(id), e);
  }
  if (setText(r.photoVals, text.c_str())) markPageStale(r.page);
}

void photoNext(TileRt& r) {
  if (PhotoState* p = findPhoto(r.photoKey)) {
    p->next = true;
    p->retryMs = 0;
    p->fails = 0;
  }
}

void photoConfig() {
  bool daily = false;
  for (const PageDef& p : s_cfg.pages)
    for (const TileDef& t : p.tiles)
      daily |= t.type == TILE_PHOTO && t.photoSlides && (t.photoSource == 1 || t.photoSource == 2);
  wallTilesDaily(daily);
}

// The loop: finished pictures to their tiles, then the next one to load. Pages not on
// screen get theirs while memory is plentiful and give them back when it is short.
void photoTick() {
  static uint32_t last = 0;
  const uint32_t now = millis();
  if (now - last < PHOTO_TICK_MS) return;
  const uint32_t step = min(now - last, 5 * PHOTO_TICK_MS);  // a pause of the loop is no time on screen
  last = now;
  takeLoaded(now);
  for (auto& p : s_photos) p->live = false;
  const bool portrait = logicalW() < logicalH(), awake = getScreenState() == SCREEN_DECK && tilesShowing(), low = photoMemoryLow();
  TileRt* load = nullptr;
  PhotoState* due = nullptr;
  bool dueVisible = false;
  for (TileRt& r : s_tiles) {
    if (!r.photo) continue;
    const TileDef& d = *r.def;
    String key = keyOf(r);
    PhotoState* p = findPhoto(key);
    while (p && p->live) p = findPhoto(key += "+");  // two tiles with one id, or none
    r.photoKey = key;
    if (!p) {
      s_photos.push_back(std::unique_ptr<PhotoState>(new PhotoState()));
      p = s_photos.back().get();
      p->key = key;
      p->slides = d.photoSlides;
    }
    p->live = true;
    const bool visible = r.page == sh.active && !r.off;
    if (visible && !p->visible) p->roomMade = false;
    p->visible = visible;
    if (p->slides != d.photoSlides) {
      p->name = "";
      p->seen.clear();
      p->slides = d.photoSlides;
      p->retryMs = p->fails = 0;
    }
    if (d.photoSlides) {
      if (p->art && visible && awake) p->onMs += step;
      const bool waiting = p->retryMs && (int32_t)(now - p->retryMs) < 0;
      const bool changed = p->portrait != portrait || p->source != d.photoSource;
      if (changed) {
        p->seen.clear();
        p->drop();
        p->name = "";
        p->retryMs = p->fails = 0;
      }
      // Not again while the last pick still waits to load.
      const bool timeUp = p->onMs >= d.photoEvery * 60000UL && p->artPath == p->want;
      if (changed || (!waiting && (!p->name.length() || p->next || timeUp))) {
        pickNext(*p, d, portrait);
        p->onMs = 0;
      }
    }
    const String want = wantedPath(*p, d);
    if (!d.photoSlides && want != p->want) p->roomMade = false;
    p->want = want;
    // Another room's picture must not stand under this caption; a slideshow keeps the last one until the next is ready.
    if (p->art && p->artPath != p->want && (!d.photoSlides || !p->want.length())) p->drop();
    if (low && !visible) p->drop();
    showArt(r, *p);
    showNote(r, *p);
    if (r.off || r.fitW <= 0 || !p->want.length()) continue;
    if (p->retryMs && (int32_t)(now - p->retryMs) < 0 && (d.photoSlides || p->want == p->failed)) continue;
    const PhotoLook look = lookOf(r);
    if (p->art && p->artPath == p->want && p->artLook == look) continue;
    if (!visible && !photoRoom(look.w, look.h, true)) continue;
    if (!load || (visible && !dueVisible)) {
      load = &r;
      due = p;
      dueVisible = visible;
    }
  }
  s_photos.erase(std::remove_if(s_photos.begin(), s_photos.end(), [](const std::unique_ptr<PhotoState>& p) { return !p->live; }),
                 s_photos.end());
  if (!load || !awake || photoLoadBusy() || wallBusy()) return;
  const PhotoLook look = lookOf(*load);
  if (!photoRoom(look.w, look.h, false)) {
    // Pictures of other pages go first, then this tile's own old one.
    bool freed = false;
    for (TileRt& r : s_tiles) {
      if (!r.photo || r.page == sh.active) continue;
      PhotoState* p = findPhoto(r.photoKey);
      if (!p || !p->art) continue;
      p->drop();
      showArt(r, *p);
      freed = true;
    }
    if (!freed && due->art) {
      due->drop();
      showArt(*load, *due);
      freed = true;
    }
    if (freed) return;  // the next tick looks again
  }
  s_loading = {due->key, due->want, look};
  if (!photoLoadStart(s_loading.path, s_loading.look)) due->fail(now, due->want);
}

}  // namespace deckui

void deckPhotoDeleted(const String& path) {
  if (deckui::s_loading.path == path) deckui::s_loading.path = "";  // its result matches no tile now
  for (auto& p : deckui::s_photos)
    if (p->artPath == path) p->drop();
}
