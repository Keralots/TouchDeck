// JPEG decode and encode for the Daily pictures. The S3 uses ROM TJpgDec and
// the esp32-camera encoder (deck_jpeg_sw.cpp); a chip with a JPEG codec uses
// the hardware (deck_jpeg_hw.cpp).
#ifndef DECK_JPEG_H
#define DECK_JPEG_H

#include <Arduino.h>
#include <soc/soc_caps.h>

namespace deck {

enum JpegResult : uint8_t { JPEG_OK, JPEG_PROGRESSIVE, JPEG_TOO_SMALL, JPEG_NO_MEMORY, JPEG_CUT, JPEG_BAD };

// Up to n bytes into buf (nullptr: skip them); fewer only at the end of the stream.
using JpegReadFn = size_t (*)(void* ctx, uint8_t* buf, size_t n);
using JpegWriteFn = size_t (*)(void* ctx, const uint8_t* data, size_t n);

// Takes the picture as it is decoded. begin: decoded size and the tallest
// block, false = no memory. block: pixels x0..x1, y0..y1 (inclusive) as packed
// RGB888 rows in R, G, B order; a block reaching x = w - 1 ends a band.
struct JpegSink {
  bool (*begin)(void* ctx, int w, int h, int bandH);
  void (*block)(void* ctx, int x0, int y0, int x1, int y1, const uint8_t* rgb);
  void* ctx;
};

// Decode the stream to at least minW x minH pixels (scaled down by a power of
// two where the decoder can). reserve: PSRAM to leave free; when set, a chip decoder
// whose output does not fit gives way to software, at full size if need be.
JpegResult jpegDecode(JpegReadFn read, void* readCtx, int minW, int minH, const JpegSink& sink, size_t reserve = 0);

// Encode w x h pixels, 3 bytes each in B, G, R order, at quality 1..100 through `write`.
bool jpegEncode(const uint8_t* bgr, int w, int h, int quality, JpegWriteFn write, void* ctx);

}  // namespace deck

#endif  // DECK_JPEG_H
