// JPEG through the chip's hardware codec (ESP32-P4). The decoder needs the
// whole file in memory and always decodes at full size; resampling is left to
// the caller. A picture whose full-size output does not fit in PSRAM (4K
// Spotlight: 24.9 MB RGB888) goes through JPEGDEC at a reduced scale instead.
#include "deck_jpeg.h"
#if SOC_JPEG_CODEC_SUPPORTED
#include <new>
#include <esp_heap_caps.h>
#include <driver/jpeg_decode.h>
#include <driver/jpeg_encode.h>
#include <JPEGDEC.h>

namespace deck {
namespace {

constexpr size_t CHUNK = 256 * 1024;
constexpr int MAX_CHUNKS = 32;  // 8 MB
constexpr size_t LOAD_FLOOR = 512 * 1024;  // PSRAM left for the software decode
constexpr int TIMEOUT_MS = 2000;
constexpr int STRIP_ROWS = 16;

// The whole file in PSRAM, in chunks: a 4K Spotlight is over 2 MB and free
// PSRAM rarely has that in one piece next to the other buffers. With less room
// the end stays in the stream, which the software decoder reads forward only.
struct JpegFile {
  uint8_t* chunk[MAX_CHUNKS] = {};
  size_t len = 0;  // bytes in chunks
  bool rest = false;
  JpegReadFn read = nullptr;  // the stream behind the chunks, at byte `pos`
  void* ctx = nullptr;
  size_t pos = 0;
  ~JpegFile() { clear(); }
  void clear() {
    for (auto& c : chunk) {
      heap_caps_free(c);
      c = nullptr;
    }
    len = 0;
  }
  // False when not even the first chunk fits.
  bool load(JpegReadFn readFn, void* readCtx) {
    read = readFn;
    ctx = readCtx;
    for (auto& c : chunk) {
      if (len && heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < LOAD_FLOOR + CHUNK) break;
      c = (uint8_t*)heap_caps_malloc(CHUNK, MALLOC_CAP_SPIRAM);
      if (!c) break;
      const size_t got = read(ctx, c, CHUNK);
      pos = len += got;
      if (got < CHUNK) return true;  // short read = end of stream
    }
    rest = true;
    return len;
  }
  size_t copy(size_t at, uint8_t* out, size_t n) const {
    n = at < len ? std::min(n, len - at) : 0;
    for (size_t done = 0; done < n;) {
      const size_t in = (at + done) % CHUNK, part = std::min(n - done, CHUNK - in);
      memcpy(out + done, chunk[(at + done) / CHUNK] + in, part);
      done += part;
    }
    return n;
  }
  // As copy(), going on in the stream. Nothing for a byte already passed there.
  size_t next(size_t at, uint8_t* out, size_t n) {
    size_t done = copy(at, out, n);
    if (!rest || done == n || at + done < pos) return done;
    if (at + done > pos) pos += read(ctx, nullptr, at + done - pos);
    if (at + done > pos) return done;
    const size_t got = read(ctx, out + done, n - done);
    pos += got;
    return done + got;
  }
};

int32_t swRead(JPEGFILE* f, uint8_t* buf, int32_t n) {
  const size_t got = n > 0 ? ((JpegFile*)f->fHandle)->next(f->iPos, buf, n) : 0;
  f->iPos += got;
  if ((int32_t)got < n) f->iSize = f->iPos;  // the end, unknown before when it was in the stream
  return got;
}

int32_t swSeek(JPEGFILE* f, int32_t pos) {
  f->iPos = constrain(pos, 0, f->iSize - 1);
  return f->iPos;
}

// The frame header among the segments before the scan, which can sit behind hundreds
// of KB of metadata: its marker, or 0. Only SOF0 (0xC0) can be decoded.
uint8_t frameHeader(const JpegFile& f, int& w, int& h) {
  uint8_t b[9];
  for (size_t at = 2; f.copy(at, b, 9) == 9 && b[0] == 0xFF;) {
    if (b[1] == 0xFF) { at++; continue; }  // fill byte
    if (b[1] == 0xDA) break;
    if (b[1] >= 0xC0 && b[1] <= 0xC3) {
      h = b[5] << 8 | b[6];
      w = b[7] << 8 | b[8];
      return b[1];
    }
    at += 2 + (b[2] << 8 | b[3]);
  }
  return 0;
}

struct SwDecode {
  JPEGDEC dec;
  const JpegSink* sink;
  int w, h;
  bool gray;
  uint8_t rgb[MAX_BUFFERED_PIXELS * 3];
};

int swDraw(JPEGDRAW* d) {
  SwDecode& s = *(SwDecode*)d->pUser;
  if (d->x >= s.w || d->y >= s.h) return 1;
  const int bw = std::min(d->iWidthUsed, s.w - d->x), bh = std::min(d->iHeight, s.h - d->y);
  if (bw * bh > MAX_BUFFERED_PIXELS) return 0;
  uint8_t* o = s.rgb;
  // RGB8888 pixels are R, G, B, A bytes in memory; grayscale is one byte.
  const uint8_t* px = (const uint8_t*)d->pPixels;
  for (int y = 0; y < bh; y++)
    for (int x = 0; x < bw; x++) {
      if (s.gray) {
        const uint8_t g = px[y * d->iWidth + x];
        *o++ = g;
        *o++ = g;
        *o++ = g;
        continue;
      }
      const uint8_t* c = px + (size_t)(y * d->iWidth + x) * 4;
      *o++ = c[0];
      *o++ = c[1];
      *o++ = c[2];
    }
  s.sink->block(s.sink->ctx, d->x, d->y, d->x + bw - 1, d->y + bh - 1, s.rgb);
  return 1;
}

// Software decode at the smallest power-of-two scale that still covers
// minW x minH; JPEG_NO_MEMORY when that is full size and allowFull is off.
JpegResult swDecode(JpegFile& file, int fullW, int fullH, int minW, int minH, const JpegSink& sink, bool allowFull) {
  int div = 1;
  while (div < 8 && fullW / (div * 2) >= minW && fullH / (div * 2) >= minH) div *= 2;
  if (div == 1 && !allowFull) return JPEG_NO_MEMORY;
  void* mem = heap_caps_malloc(sizeof(SwDecode), MALLOC_CAP_SPIRAM);
  if (!mem) return JPEG_NO_MEMORY;
  SwDecode* s = new (mem) SwDecode();
  s->sink = &sink;
  s->w = fullW / div;
  s->h = fullH / div;
  JpegResult r = JPEG_BAD;
  if (s->dec.open(&file, file.rest ? INT32_MAX : (int)file.len, nullptr, swRead, swSeek, swDraw)) {
    // RGB565 bands smooth gradients before the resample. A grayscale JPEG gives
    // 16-bit pixels whatever the type in JPEGDEC 1.8.5, so it gets 8-bit gray.
    s->gray = s->dec.getBpp() == 8;
    s->dec.setPixelType(s->gray ? EIGHT_BIT_GRAYSCALE : RGB8888);
    if (s->gray) s->dec.setMaxOutputSize(div == 1 ? 32 : 128);  // 2048 px of 8x8 or 4x4 MCUs, the rgb buffer
    s->dec.setUserPointer(s);
    if (!sink.begin(sink.ctx, s->w, s->h, 16)) r = JPEG_NO_MEMORY;
    else if (s->dec.decode(0, 0, div)) r = JPEG_OK;
    s->dec.close();
  }
  s->~SwDecode();
  heap_caps_free(mem);
  return r;
}

}  // namespace

JpegResult jpegDecode(JpegReadFn read, void* readCtx, int minW, int minH, const JpegSink& sink, size_t reserve) {
  JpegFile file;
  if (!file.load(read, readCtx)) return JPEG_NO_MEMORY;
  const uint8_t* head = file.chunk[0];
  const size_t len = file.len;
  if (len < 4 || head[0] != 0xFF || head[1] != 0xD8) return len ? JPEG_BAD : JPEG_CUT;
  int fullW = 0, fullH = 0;
  const uint8_t sof = frameHeader(file, fullW, fullH);
  if (sof == 0xC2) return JPEG_PROGRESSIVE;
  if (sof != 0xC0 || fullW <= 0 || fullH <= 0) return JPEG_BAD;
  if (fullW < minW || fullH < minH) return JPEG_TOO_SMALL;
  if (file.rest) return swDecode(file, fullW, fullH, minW, minH, sink, true);
  // The engine writes whole MCUs: room for 16-aligned rows and columns.
  const uint32_t aw = (fullW + 15) & ~15u, ah = (fullH + 15) & ~15u;
  jpeg_decode_memory_alloc_cfg_t inCfg = {JPEG_DEC_ALLOC_INPUT_BUFFER};
  jpeg_decode_memory_alloc_cfg_t outCfg = {JPEG_DEC_ALLOC_OUTPUT_BUFFER};
  size_t inSize = 0, outSize = 0;
  const size_t outBytes = (size_t)aw * ah * 3;
  const bool fits = !reserve || heap_caps_get_free_size(MALLOC_CAP_SPIRAM) >= outBytes + len + reserve;
  uint8_t* px = fits ? (uint8_t*)jpeg_alloc_decoder_mem(outBytes, &outCfg, &outSize) : nullptr;
  uint8_t* in = px ? (uint8_t*)jpeg_alloc_decoder_mem(len, &inCfg, &inSize) : nullptr;
  if (!in) {
    free(px);
    return swDecode(file, fullW, fullH, minW, minH, sink, reserve > 0);
  }
  file.copy(0, in, len);
  file.clear();
  jpeg_decoder_handle_t dec = nullptr;
  jpeg_decode_engine_cfg_t eng = {};
  eng.timeout_ms = TIMEOUT_MS;
  jpeg_decode_cfg_t cfg = {};
  cfg.output_format = JPEG_DECODE_OUT_FORMAT_RGB888;
  cfg.rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_RGB;
  cfg.conv_std = JPEG_YUV_RGB_CONV_STD_BT601;
  uint32_t got = 0;
  esp_err_t e = jpeg_new_decoder_engine(&eng, &dec);
  if (e == ESP_OK) e = jpeg_decoder_process(dec, &cfg, in, len, px, outSize, &got);
  if (dec) jpeg_del_decoder_engine(dec);
  free(in);
  if (e != ESP_OK) {
    free(px);
    return JPEG_BAD;
  }
  // Rows padded to the aligned width: pack them.
  const int w = fullW, h = fullH;
  const size_t row = (size_t)w * 3;
  if (got >= (size_t)aw * h * 3 && aw != (uint32_t)w)
    for (int y = 1; y < h; y++) memmove(px + y * row, px + (size_t)y * aw * 3, row);
  // Handed over in full-width strips, so the sink needs no full-size copy.
  if (!sink.begin(sink.ctx, w, h, STRIP_ROWS)) {
    free(px);
    return JPEG_NO_MEMORY;
  }
  for (int y = 0; y < h; y += STRIP_ROWS)
    sink.block(sink.ctx, 0, y, w - 1, std::min(y + STRIP_ROWS, h) - 1, px + y * row);
  free(px);
  return JPEG_OK;
}

bool jpegEncode(const uint8_t* bgr, int w, int h, int quality, JpegWriteFn write, void* ctx) {
  jpeg_encode_memory_alloc_cfg_t outCfg = {JPEG_ENC_ALLOC_OUTPUT_BUFFER};
  const size_t rawSize = (size_t)w * h * 3;
  size_t outSize = 0;
  uint8_t* out = (uint8_t*)jpeg_alloc_encoder_mem(rawSize / 2, &outCfg, &outSize);
  bool ok = false;
  if (out) {
    jpeg_encoder_handle_t enc = nullptr;
    jpeg_encode_engine_cfg_t eng = {};
    eng.timeout_ms = TIMEOUT_MS;
    jpeg_encode_cfg_t cfg = {};
    cfg.width = w;
    cfg.height = h;
    cfg.src_type = JPEG_ENCODE_IN_FORMAT_RGB888;
    cfg.sub_sample = JPEG_DOWN_SAMPLING_YUV420;
    cfg.image_quality = quality;
    uint32_t len = 0;
    esp_err_t e = jpeg_new_encoder_engine(&eng, &enc);
    if (e == ESP_OK) e = jpeg_encoder_process(enc, &cfg, bgr, rawSize, out, outSize, &len);
    if (enc) jpeg_del_encoder_engine(enc);
    if (e != ESP_OK) Serial.printf("JPEG: encode %dx%d failed: %s\n", w, h, esp_err_to_name(e));
    ok = e == ESP_OK && write(ctx, out, len) == len;
  }
  free(out);
  return ok;
}

}  // namespace deck

#endif  // SOC_JPEG_CODEC_SUPPORTED
