// Pictures for photo tiles. See deck_photo.h.
#include "deck_photo.h"
#include "deck_config.h"
#include "deck_jpeg.h"
#include "deck_scale.h"

#include <LittleFS.h>
#include <algorithm>

namespace deck {
namespace {

// PSRAM left free for the rest of the deck.
#if SOC_JPEG_CODEC_SUPPORTED
constexpr size_t PSRAM_RESERVE = 1024 * 1024;
#else
constexpr size_t PSRAM_RESERVE = 256 * 1024;
#endif
constexpr size_t PSRAM_SPARE = 3 * PSRAM_RESERVE;  // for pictures of pages not on screen
constexpr size_t FLASH_JPEG = 200 * 1024;

enum LoadState : uint8_t { LOAD_IDLE, LOAD_RUNNING, LOAD_READY };
struct LoadJob {
  char path[48];
  PhotoLook look;
  uint16_t* pixels;
  bool noMemory;
};
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
LoadState s_state = LOAD_IDLE;
LoadJob s_job = {};

LoadState loadState() {
  portENTER_CRITICAL(&s_mux);
  const LoadState st = s_state;
  portEXIT_CRITICAL(&s_mux);
  return st;
}

// Width and height from the frame header; false for a progressive or broken file.
bool jpegSize(File& f, int& w, int& h) {
  uint8_t b[9];
  if (!f.seek(0) || f.read(b, 2) != 2 || b[0] != 0xFF || b[1] != 0xD8) return false;
  for (size_t at = 2; f.seek(at) && f.read(b, 9) == 9 && b[0] == 0xFF;) {
    if (b[1] == 0xFF) { at++; continue; }  // fill byte
    if (b[1] == 0xC0) {
      h = b[5] << 8 | b[6];
      w = b[7] << 8 | b[8];
      return w > 0 && h > 0;
    }
    if ((b[1] >= 0xC1 && b[1] <= 0xC3) || b[1] == 0xDA) return false;
    at += 2 + (b[2] << 8 | b[3]);
  }
  return false;
}

File openPicture(const char* path) {
  File f = wallFs().open(path, "r");
  if (f) f.setBufferSize(8192);  // over 4 KB: malloc takes it from PSRAM
  return f;
}

size_t readFile(void* ctx, uint8_t* buf, size_t n) {
  File& f = *(File*)ctx;
  if (buf) return f.read(buf, n);
  const size_t pos = f.position(), skip = std::min(n, f.size() - pos);
  return f.seek(pos + skip) ? skip : 0;
}

struct Output {
  uint16_t* px;
  PhotoLook look;
  // Share of the light kept in row y, in 1/256: the caption is white on any picture.
  int keep(int y) const {
    if (look.shade == SHADE_ALL) return 150;
    if (look.shade == SHADE_NONE || look.shadeH <= 0) return 256;
    const int in = look.shade == SHADE_BOTTOM ? y - (look.h - look.shadeH) : look.shadeH - 1 - y;
    if (in <= 0) return 256;
    float t = (float)in / look.shadeH;
    t = t * t * (3 - 2 * t);
    return 256 - (int)(190 * t);
  }
};

void scaledRow(void* ctx, int y, const float* rgb) {
  const Output& o = *(Output*)ctx;
  const int keep = o.keep(y);
  uint16_t* d = o.px + (size_t)y * o.look.w;
  const auto ch = [keep](float v) { return (int)(constrain(v, 0.0f, 255.0f) * keep + 128) >> 8; };
  for (int x = 0; x < o.look.w; x++, rgb += 3) d[x] = wallDither565(ch(rgb[0]), ch(rgb[1]), ch(rgb[2]), x, y);
}

void artRow(void* ctx, int y, const uint8_t* rgb) {
  const Output& o = *(Output*)ctx;
  const int keep = o.keep(y);
  uint16_t* d = o.px + (size_t)y * o.look.w;
  for (int x = 0; x < o.look.w; x++, rgb += 3)
    d[x] = wallDither565(rgb[0] * keep >> 8, rgb[1] * keep >> 8, rgb[2] * keep >> 8, x, y);
}

bool loadPicture(const char* path, const PhotoLook& look, uint16_t* px, bool& noMemory) {
  Output out = {px, look};
  const int art = wallArtIndex(path);
  if (art >= 0) return artDraw(art, look.w, look.h, wallArtTime(path), artRow, &out);
  File f = openPicture(path);
  int sw, sh;
  if (!f || !jpegSize(f, sw, sh) || !f.seek(0)) return false;
  AreaScaler scale;
  scale.tw = look.w;
  scale.th = look.h;
  scale.focusX = look.focusX / 100.0f;
  scale.focusY = look.focusY / 100.0f;
  scale.row = scaledRow;
  scale.ctx = &out;
  const JpegSink sink = {
      [](void* ctx, int w, int h, int bandH) { return ((AreaScaler*)ctx)->begin(w, h, bandH); },
      [](void* ctx, int x0, int y0, int x1, int y1, const uint8_t* rgb) {
        ((AreaScaler*)ctx)->block(x0, y0, x1, y1, rgb);
      },
      &scale};
  // A picture smaller than the tile is scaled up, so it asks for no more than its own size.
  const JpegResult r = jpegDecode(readFile, &f, std::min<int>(look.w, sw), std::min<int>(look.h, sh), sink, PSRAM_RESERVE);
  noMemory = r == JPEG_NO_MEMORY;
  if (r != JPEG_OK) Serial.printf("Deck: photo %s: decode error %d\n", path, (int)r);
  return r == JPEG_OK && scale.y == look.h;
}

void loadJob() {
  portENTER_CRITICAL(&s_mux);
  LoadJob job = s_job;
  portEXIT_CRITICAL(&s_mux);
  const uint32_t start = millis();
  const size_t bytes = (size_t)job.look.w * job.look.h * 2;
  if (photoRoom(job.look.w, job.look.h, false))
    job.pixels = (uint16_t*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
  job.noMemory = !job.pixels;
  if (job.pixels && !loadPicture(job.path, job.look, job.pixels, job.noMemory)) {
    heap_caps_free(job.pixels);
    job.pixels = nullptr;
  }
  Serial.printf("Deck: photo %s %dx%d %s %lu ms\n", job.path, job.look.w, job.look.h, job.pixels ? "ok" : job.noMemory ? "no memory" : "failed",
                (unsigned long)(millis() - start));
  portENTER_CRITICAL(&s_mux);
  s_job = job;
  s_state = LOAD_READY;
  portEXIT_CRITICAL(&s_mux);
}

}  // namespace

const char* photoDir() { return wallOnSd() ? "/touchdeck/photos" : "/photos"; }
const char* photoTemp() { return wallOnSd() ? "/touchdeck/photos/upload.up" : "/photos/upload.up"; }
size_t photoMaxBytes() { return wallOnSd() ? WALL_MAX_JPEG : std::min(WALL_MAX_JPEG, FLASH_JPEG); }

bool photoRoom(int w, int h, bool spare) {
  return heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >= (size_t)w * h * 2 + (spare ? PSRAM_SPARE : PSRAM_RESERVE);
}

bool photoMemoryLow() { return heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < PSRAM_RESERVE; }

int photoMax() { return wallOnSd() ? PHOTO_SD_MAX : PHOTO_FLASH_MAX; }

WallFiles photoFiles() {
  WallFiles files;
  if (!wallOnSd() && !deckFsReady()) return files;
  if (!wallFs().exists(photoDir())) return files;
  File dir = wallFs().open(photoDir());
  if (!dir || !dir.isDirectory()) return files;
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    String name = f.name();
    name = name.substring(name.lastIndexOf('/') + 1);
    if (!f.isDirectory() && wallValidName(name)) files.push_back({wallId(name), f.size(), 0});
  }
  std::sort(files.begin(), files.end(), [](const WallFile& a, const WallFile& b) { return a.id < b.id; });
  return files;
}

bool photoValidate(const char* path) {
  File f = openPicture(path);
  int w, h;
  if (!f || !jpegSize(f, w, h) || w < 32 || h < 32 || w > 4096 || h > 4096) return false;
  // The end marker: an upload cut short has none.
  uint8_t end[2];
  return f.seek(f.size() - 2) && f.read(end, 2) == 2 && end[0] == 0xFF && end[1] == 0xD9;
}

bool photoLoadBusy() { return loadState() != LOAD_IDLE; }

bool photoLoadStart(const String& path, const PhotoLook& look) {
  if (photoLoadBusy() || look.w <= 0 || look.h <= 0 || path.length() >= sizeof(s_job.path)) return false;
  LoadJob job = {};
  strlcpy(job.path, path.c_str(), sizeof(job.path));
  job.look = look;
  portENTER_CRITICAL(&s_mux);
  s_job = job;
  s_state = LOAD_RUNNING;
  portEXIT_CRITICAL(&s_mux);
  if (wallRunWorker(loadJob, wallOnSd(), "deck_photo", JPEG_STACK)) return true;
  portENTER_CRITICAL(&s_mux);
  s_state = LOAD_IDLE;
  portEXIT_CRITICAL(&s_mux);
  return false;
}

bool photoLoadTake(uint16_t*& pixels, bool& noMemory) {
  if (loadState() != LOAD_READY) return false;
  portENTER_CRITICAL(&s_mux);
  pixels = s_job.pixels;
  noMemory = s_job.noMemory;
  s_job.pixels = nullptr;
  s_state = LOAD_IDLE;
  portEXIT_CRITICAL(&s_mux);
  return true;
}

}  // namespace deck
