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
  bool live = false;           // a tile uses it (prune mark)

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

PhotoLook lookOf(const TileRt& r) {
  PhotoLook k;
  k.w = lv_obj_get_width(r.obj);
  k.h = lv_obj_get_height(r.obj);
  k.focusX = r.def->focusX;
  k.focusY = r.def->focusY;
  if (r.def->label.length()) {
    const CaptionPos at = r.def->captionPos;
    k.shade = at == CAP_CENTER ? SHADE_ALL : at == CAP_TOP_LEFT || at == CAP_TOP ? SHADE_TOP : SHADE_BOTTOM;
    if (k.shade != SHADE_ALL)
      k.shadeH = min((int)k.h, lineH(lv_obj_get_style_text_font(r.name, LV_PART_MAIN)) * 2 + 18);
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

// Slideshow: the picture after p.name, or a random one not shown in this round.
void pickNext(PhotoState& p, const TileDef& d, bool portrait) {
  const WallFiles files = wallSourceFiles(portrait, d.photoSource);
  p.next = false;
  p.portrait = portrait;
  p.source = d.photoSource;
  if (files.empty()) {
    p.name = "";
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
  if (!photoLoadTake(pixels)) return;
  PhotoState* p = findPhoto(s_loading.key);
  if (!p || p->want != s_loading.path) {  // the tile is gone or shows another picture by now
    heap_caps_free(pixels);
    return;
  }
  if (!pixels) {
    p->fail(now, s_loading.path);  // a slideshow moves on: the file may be gone from the gallery
    return;
  }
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
  r.name = lv_label_create(t);
  lv_label_set_long_mode(r.name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_style_text_color(r.name, r.def->hasTextColor ? lv_color_hex(r.def->textColor) : lv_color_white(), 0);
  lv_label_set_text(r.name, r.def->label.c_str());
  showObj(r.name, r.def->label.length() > 0);
}

void fitPhoto(TileRt& r, int cw, int ch) {
  const lv_font_t* f = captionFont(*r.def, cw);
  setFont(r.name, f);
  lv_obj_set_size(r.name, cw, lineH(f));
  static const lv_align_t kAlign[] = {LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_BOTTOM_MID, LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_MID,
                                      LV_ALIGN_CENTER};
  const CaptionPos at = r.def->captionPos;
  lv_obj_set_style_text_align(r.name, at == CAP_BOTTOM_LEFT || at == CAP_TOP_LEFT ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(r.name, kAlign[at], 0, 0);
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
  const bool portrait = logicalW() < logicalH(), awake = cameraAwake(), low = photoMemoryLow();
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
      }
      // Not again while the last pick still waits to load.
      const bool timeUp = p->onMs >= d.photoEvery * 60000UL && p->artPath == p->want;
      if (changed || !p->name.length() || (!waiting && (p->next || timeUp))) {
        pickNext(*p, d, portrait);
        p->onMs = 0;
      }
    }
    p->want = wantedPath(*p, d);
    // Another room's picture must not stand under this caption; a slideshow keeps the last one until the next is ready.
    if (p->art && p->artPath != p->want && (!d.photoSlides || !p->want.length())) p->drop();
    if (low && !visible) p->drop();
    showArt(r, *p);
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

void deckPhotoDeleted(const String& name) {
  const String path = String(deck::photoDir()) + "/" + name;
  for (auto& p : deckui::s_photos)
    if (p->artPath == path) p->drop();
}
