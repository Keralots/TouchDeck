// Pictures for photo tiles: the store of tile pictures (apart from the wallpaper
// galleries, so rotation and clean-up never touch them) and a loader that scales any
// stored or built-in picture to a tile.
#ifndef DECK_PHOTO_H
#define DECK_PHOTO_H

#include <Arduino.h>
#include "deck_wall.h"

namespace deck {

constexpr int PHOTO_FLASH_MAX = 12;  // without a microSD card
constexpr int PHOTO_SD_MAX = 100;

const char* photoDir();
const char* photoTemp();  // an upload before it is accepted
int photoMax();
size_t photoMaxBytes();  // per picture; smaller in flash, which other files share
WallFiles photoFiles();   // by name
// A baseline JPEG the loader can take.
bool photoValidate(const char* path);

enum PhotoShade : uint8_t { SHADE_NONE = 0, SHADE_BOTTOM, SHADE_TOP, SHADE_ALL };
struct PhotoLook {
  int16_t w = 0, h = 0;
  uint8_t focusX = 50, focusY = 50;  // %, the part a crop keeps
  PhotoShade shade = SHADE_NONE;     // darkened under the caption
  int16_t shadeH = 0;                // px, SHADE_BOTTOM and SHADE_TOP
  bool operator==(const PhotoLook& o) const {
    return w == o.w && h == o.h && focusX == o.focusX && focusY == o.focusY && shade == o.shade && shadeH == o.shadeH;
  }
};

// Whether a w x h picture fits; spare: without pushing into what the rest of the deck may want.
bool photoRoom(int w, int h, bool spare);
bool photoMemoryLow();

// Loop task only, one picture at a time. path: a file on wallFs() or "b/0000000N.jpg".
bool photoLoadStart(const String& path, const PhotoLook& look);
bool photoLoadBusy();
// True once per started load. pixels: RGB565, the caller's to free; nullptr = failed.
bool photoLoadTake(uint16_t*& pixels, bool& noMemory);

}  // namespace deck

#endif  // DECK_PHOTO_H
