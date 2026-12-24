// Area-average resize of a JPEG while it is decoded: crops to the target's shape and
// hands over finished rows, so the full-size picture never sits in memory.
#ifndef DECK_SCALE_H
#define DECK_SCALE_H

#include <Arduino.h>

namespace deck {

struct AreaScaler {
  // Set by the caller.
  int tw = 0, th = 0;            // target size
  float focusX = 0.5f, focusY = 0.5f;  // which part the crop keeps, 0..1
  void (*row)(void* ctx, int y, const float* rgb) = nullptr;  // tw * 3 values 0..255, R, G, B
  void* ctx = nullptr;

  int y = 0;  // target rows done; th = complete

  AreaScaler() = default;
  AreaScaler(const AreaScaler&) = delete;
  AreaScaler& operator=(const AreaScaler&) = delete;
  ~AreaScaler() { release(); }
  // As JpegSink wants them.
  bool begin(int w, int h, int bandH);
  void block(int x0, int y0, int x1, int y1, const uint8_t* rgb);
  void release();

 private:
  void areaRow(const uint8_t* src, float* out) const;
  void foldBand(int top, int bottom);

  uint8_t* band_ = nullptr;
  float* acc_ = nullptr;
  int w_ = 0, h_ = 0, bandW_ = 0, left_ = 0, bottom_ = 0, sy_ = 0;
  float cx_ = 0, cy_ = 0, fx_ = 0, fy_ = 0;
};

}  // namespace deck

#endif  // DECK_SCALE_H
