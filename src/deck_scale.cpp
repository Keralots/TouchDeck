// Area-average resize of a JPEG while it is decoded. See deck_scale.h.
#include "deck_scale.h"

#include <esp_heap_caps.h>
#include <math.h>
#include <algorithm>

namespace deck {

void AreaScaler::release() {
  heap_caps_free(band_);
  heap_caps_free(acc_);
  band_ = nullptr;
  acc_ = nullptr;
}

// Decoded size known: the crop to the target aspect and the buffers.
bool AreaScaler::begin(int w, int h, int bandH) {
  release();
  w_ = w;
  h_ = h;
  y = 0;
  float cw = w, ch = h;
  if ((float)w / h > (float)tw / th) cw = h * (float)tw / th;
  else ch = w * (float)th / tw;
  cx_ = (w - cw) * focusX;
  cy_ = (h - ch) * focusY;
  fx_ = cw / tw;
  fy_ = ch / th;
  left_ = (int)cx_;
  sy_ = (int)cy_;
  bandW_ = std::min((int)ceilf(cx_ + (tw - 1) * fx_ + fx_), w) - left_;
  bottom_ = std::min((int)ceilf(cy_ + (th - 1) * fy_ + fy_), h);
  band_ = (uint8_t*)heap_caps_malloc((size_t)bandW_ * bandH * 3, MALLOC_CAP_SPIRAM);
  acc_ = (float*)heap_caps_calloc(tw * 3 * 2, sizeof(float), MALLOC_CAP_SPIRAM);
  return band_ && acc_;
}

// Filter the cropped part of one source row without changing its pixel weights.
void AreaScaler::areaRow(const uint8_t* src, float* out) const {
  for (int x = 0; x < tw; x++) {
    const float a = cx_ + x * fx_, b = a + fx_;
    float r = 0, g = 0, bl = 0;
    for (int sx = (int)a; sx < (int)ceilf(b) && sx < w_; sx++) {
      const float w = fminf(b, sx + 1) - fmaxf(a, sx);
      const uint8_t* p = src + (sx - left_) * 3;
      r += w * p[0];
      g += w * p[1];
      bl += w * p[2];
    }
    out[x * 3] = r / fx_;
    out[x * 3 + 1] = g / fx_;
    out[x * 3 + 2] = bl / fx_;
  }
}

// Fold each completed band into the current filter window before reusing it.
// A fractional boundary row also contributes to the next target row here.
void AreaScaler::foldBand(int top, int bottom) {
  float* line = acc_ + tw * 3;
  while (y < th) {
    const float a = cy_ + y * fy_, b = a + fy_;
    const int end = std::min((int)ceilf(b), h_);
    for (; sy_ < end && sy_ <= bottom; sy_++) {
      const float w = fminf(b, sy_ + 1) - fmaxf(a, sy_);
      areaRow(band_ + (size_t)(sy_ - top) * bandW_ * 3, line);
      for (int i = 0; i < tw * 3; i++) acc_[i] += w * line[i];
    }
    if (sy_ < end) break;
    for (int i = 0; i < tw * 3; i++) line[i] = acc_[i] / fy_;
    row(ctx, y, line);
    if ((y & 15) == 15) vTaskDelay(1);
    y++;
    sy_ = (int)(cy_ + y * fy_);
    memset(acc_, 0, tw * 3 * sizeof(float));
  }
}

void AreaScaler::block(int x0, int y0, int x1, int y1, const uint8_t* src) {
  const int rw = x1 - x0 + 1;
  const int left = std::max(x0, left_);
  const int right = std::min(x1 + 1, left_ + bandW_);
  if (left < right && y < th) {
    for (int sy = std::max(y0, sy_); sy <= y1 && sy < bottom_; sy++) {
      memcpy(band_ + ((size_t)(sy - y0) * bandW_ + left - left_) * 3,
             src + ((size_t)(sy - y0) * rw + left - x0) * 3, (right - left) * 3);
    }
  }
  if (x1 + 1 >= w_) foldBand(y0, y1);
}

}  // namespace deck
