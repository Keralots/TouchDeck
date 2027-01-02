// Glass wallpaper galleries and PSRAM image loading.
#ifndef DECK_WALL_H
#define DECK_WALL_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <lvgl.h>
#include <soc/soc_caps.h>
#include "deck_sd.h"
#include "board.h"
#include "deck_blue_noise.h"
#include "deck_art.h"

namespace deck {

constexpr uint32_t WALL_IDLE_MS = 30000;
constexpr size_t WALL_RESERVE = 256 * 1024;
// 200 KB for a 320x480 screen, scaled with the screen area.
constexpr size_t WALL_MAX_JPEG = (size_t)(200ull * 1024 * BOARD_PANEL_W * BOARD_PANEL_H / (320 * 480));
struct WallFile {
  uint64_t id;
  size_t size;
  uint32_t date;
  bool qualified = false;
  String name() const;
};
using WallFiles = WallVector<WallFile>;
// Worker stack for a JPEG decode: the P4's engine driver needs more.
#if SOC_JPEG_CODEC_SUPPORTED
constexpr uint32_t JPEG_STACK = 8192;
#else
constexpr uint32_t JPEG_STACK = 6144;
#endif
uint64_t wallId(const String& name);
bool wallValidRef(const String& name);
// "b/0000000N.jpg" = built-in picture N, -1 for any other name.
int wallArtIndex(const String& name);
bool wallExists(bool portrait, const String& name);
void wallRebuildIndex();
void wallIndexChanged(bool portrait, bool daily, const String& name);
bool wallRemoveFile(bool portrait, bool daily, const String& name, bool protect = false);
// Slots: wallpaper, queued wallpaper, frame, queued frame, three source pins, pending pin.
void wallProtect(bool portrait, int slot, const String& name);
bool wallValidName(const String& name);
// Galleries: own uploads or daily downloads. Built-in pictures have no files.
const char* wallDir(bool portrait, bool daily);
bool wallDaily();
void wallTilesDaily(bool on);  // photo tiles show the daily gallery: keep downloading
// Loop task only, after dispSettings.wallSource changed.
// 0 = own, 1 = daily, 2 = both, 3 = built-in.
uint8_t wallSource();
void wallSetSource(uint8_t source);
String wallGalleryPath(bool portrait, const String& name = "");
// The pictures of the source; the built-in ones while it has none.
WallFiles wallFiles(bool portrait);
// The photo frame's source (0..3 like wallSource) and its pictures, every name qualified.
uint8_t wallFrameSource();
WallFiles wallFrameFiles(bool portrait);
// The pictures of any source (0..3 like wallSource), every name qualified. fallback: the built-in ones while it has none.
WallFiles wallSourceFiles(bool portrait, uint8_t source, bool fallback = true);
// The light a built-in picture is drawn in now (the wallpaper's "follow the time of day").
ArtTime wallArtTime(const char* ref);
WallFiles wallArtFiles();
WallFiles wallListDir(const char* path);
String wallCurrent(bool portrait);
String wallPinned(bool portrait);
bool wallPin(bool portrait, const String& name);
void wallClearPin(bool portrait);
bool wallValidateJpeg(const char* path, bool portrait);
// Worker from wallRunWorker only. Undimmed RGB565, no full-size scratch.
bool wallLoadPicture(const char* path, int w, int h, uint16_t* pixels);
// Runs a picture job off the loop task. SD jobs share one long-lived worker with
// a PSRAM stack; LittleFS jobs get a short-lived task with an internal stack.
bool wallRunWorker(void (*job)(), bool onSd, const char* name, uint32_t stack = 6144);
// Loop task only. Requests replace older jobs without touching their buffers.
void wallRequest(bool portrait, const String& name);
bool wallNext(bool portrait);
// Files that did not load (another screen's size, damaged) are skipped until a restart or
// until they leave the gallery. False for a built-in picture.
bool wallMarkBad(bool portrait, const String& name);
// files without those; the built-in ones when none is left.
WallFiles wallSkipBad(bool portrait, WallFiles files);
void wallGalleryChanged(bool portrait);
void wallInvalidateJobs();
// Poll/start work, then commit only after the UI has stopped gestures.
// makeRoom(picture): called before a job starts, to free PSRAM the UI can rebuild;
// picture false = only the light of the shown picture is drawn again (small).
// hidden: the deck is not seen (photo frame, dark screen): only the night picture
// and the light follow the clock, and the result goes in at once on wake.
bool wallPoll(int w, int h, bool idle, bool canSwitch, void (*makeRoom)(bool picture) = nullptr,
              bool hidden = false);
void wallCommit();
// PSRAM had no block for the new wallpaper beside the old one: the UI rebuilds
// its pages, so wallLoad can free the old one first. The request is kept.
bool wallNeedsRoom(bool& automatic);
// The automatic change interval starts again (the photo frame covered the wallpaper).
void wallRestartTimer();
// Night picture: a hand-picked picture stays until the next sunset or sunrise;
// the setting changed; the night picture is on screen.
void wallNightSkip(bool portrait);
void wallNightChanged();

// Where the wallpaper for a w x h screen lives on LittleFS.
const char* wallPath(int w, int h);
// Load the w x h wallpaper (a plain gradient when there is nothing else),
// darken it by dimPct and blur a copy by blurR px (0 = an unblurred copy).
// False when memory is short or the selected JPEG cannot be decoded.
bool wallLoad(int w, int h, int blurR, int dimPct);
void wallFree();
// Changes whenever the images are freed or reloaded, including failed loads.
uint32_t wallGeneration();
// The built-in scene on screen and the light and dim it was drawn with;
// -1 for a photo, or while the scene is being redrawn in place.
int wallLiveScene(ArtTime& at, int& dimPct);
// An own or daily picture is on screen and settled (not a built-in scene).
bool wallPhotoLive(int& dimPct);

// Photo effects a picture carries in its own file: a JPEG APP10 segment "TDFX\0" + JSON
// {"v":1,"fx":layers,"glow":"x,y,r;...","col":[...],"amt":[...],"spd":[...]} right after SOI,
// so uploads and downloads keep it. Arrays are per layer in bit order; missing = defaults.
constexpr uint8_t WALL_FX_LAYERS = 31;  // glow 1, sparks 2, embers 4, smoke 8, glitch 16
constexpr int WALL_FX_N = 5, WALL_FX_COLORS = 4;  // glitch has no colour
constexpr uint32_t WALL_FX_COLOR[WALL_FX_COLORS] = {0x78C8FF, 0xFF28C8, 0x6EBEFF, 0x285FD2};
constexpr int WALL_FX_PCT_MIN = 10, WALL_FX_PCT_MAX = 300;
// amt: glow/smoke strength, spark/ember count, glitch slices; spd: motion, glitch = how often. In %.
struct WallFx {
  uint8_t layers = 0;
  char glow[64] = "";
  uint32_t color[WALL_FX_COLORS] = {WALL_FX_COLOR[0], WALL_FX_COLOR[1], WALL_FX_COLOR[2], WALL_FX_COLOR[3]};
  uint16_t amount[WALL_FX_N] = {100, 100, 100, 100, 100};
  uint16_t speed[WALL_FX_N] = {100, 100, 100, 100, 100};
  bool operator==(const WallFx& o) const {
    return layers == o.layers && !strcmp(glow, o.glow) && !memcmp(color, o.color, sizeof(color)) &&
           !memcmp(amount, o.amount, sizeof(amount)) && !memcmp(speed, o.speed, sizeof(speed));
  }
  bool operator!=(const WallFx& o) const { return !(*this == o); }
};
// JSON object without "v"; missing or bad entries read as defaults.
void wallFxFromJson(JsonVariantConst j, WallFx& fx);
void wallFxToJson(const WallFx& fx, JsonObject j);
bool wallFxRead(const char* path, WallFx& fx);
bool wallFxRewrite(const char* path, const WallFx& fx);  // the file only, see wallFxWrite
// A rewrite cut short leaves "<name>.jpg.old" (the original, set aside) or "<name>.jpg.fx" (the new one).
bool wallFxLeftover(const char* name);
// Full VFS paths: puts a set-aside original back when its picture is missing (true), else deletes the leftover.
bool wallFxRecover(const String& leftover, const String& jpg);
// Loop task: rewrites the picture with fx (layers 0 and no glow drop the segment).
// False while a wallpaper job runs or on a file error.
bool wallFxWrite(bool portrait, const String& name, const WallFx& fx);
// The effects of the picture on screen (none for built-in scenes).
const WallFx& wallPhotoFx();
// A new wallpaper or new light is being made or waits to go in.
bool wallBusy();
bool wallJobRunning();
// The picture (RGB565, dimmed for the text on it) and its blurred copy
// (RGB888, so the glass keeps its precision until wallDither565);
// nullptr when not loaded.
const lv_image_dsc_t* wallSharp();
const lv_image_dsc_t* wallBlur();
// Near-gaussian blur of one 8-bit plane in place (tmp: scratch of the same size).
void wallBlurPlane(uint8_t* p, uint8_t* tmp, int w, int h, int r);
// Dither threshold at (x, y), in 1/32640 of a level.
inline int wallDitherT(int x, int y) { return (BLUE_NOISE[y & 63][x & 63] * 2 + 1) * 255; }
constexpr int WALL_DITHER_ONE = 32640;

// An 8-bit colour as RGB565, dithered by its screen position: a smooth 8-bit
// gradient becomes a fine grain of neighbouring RGB565 levels instead of coloured
// steps. Green runs against red and blue, which evens out the brightness.
// Inline: per pixel loops.
inline uint16_t wallDither565(int r, int g, int b, int x, int y) {
  const int t = wallDitherT(x, y);
  // n / 32640 as a multiply: exact for every n up to 255 * 63 * 128 + 32640 (checked), and a divide is slow on the P4.
  const auto div = [](int n) { return (int)(((uint64_t)(uint32_t)n * 2105377u) >> 36); };
  int r5 = div(r * 31 * 128 + t), g6 = div(g * 63 * 128 + WALL_DITHER_ONE - t), b5 = div(b * 31 * 128 + t);
  if (r5 > 31) r5 = 31;
  if (g6 > 63) g6 = 63;
  if (b5 > 31) b5 = 31;
  return (uint16_t)(r5 << 11 | g6 << 5 | b5);
}

// Box pixel at screen (x, y): photo c (RGB565) kept by keep/255 under the text
// patch argb at ta/255, dithered like wallDither565 (plain RGB565 shows bands).
// Sums are in 1/65025 of a level, so keep 255 with no text returns c unchanged.
inline uint16_t frameClockPixel(uint16_t c, uint32_t keep, uint32_t argb, uint32_t ta, int x, int y) {
  // n / 65025 as a multiply, exact up to 63 * 65025 + 64516 (checked).
  const auto div = [](uint32_t n) { return (uint32_t)(((uint64_t)n * 2113633u) >> 37); };
  const uint32_t k = keep * (255 - ta), bn = BLUE_NOISE[y & 63][x & 63];
  const uint32_t t = (2 * bn + 1) * 508, tg = (127 - 2 * bn) * 508;
  uint32_t r5 = div((c >> 11) * k + (argb >> 16 & 255) * 31 * ta + t);
  uint32_t g6 = div((c >> 5 & 63) * k + (argb >> 8 & 255) * 63 * ta + tg);
  uint32_t b5 = div((c & 31) * k + (argb & 255) * 31 * ta + t);
  if (r5 > 31) r5 = 31;
  if (g6 > 63) g6 = 63;
  if (b5 > 31) b5 = 31;
  return (uint16_t)(r5 << 11 | g6 << 5 | b5);
}

}  // namespace deck

#endif  // DECK_WALL_H
