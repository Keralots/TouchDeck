// MJPEG stream client for the camera card (#24). A task of its own reads one
// multipart/x-mixed-replace stream, decodes each frame with TJpgDec straight into a
// PSRAM slot and lets the UI flip to it; frames that arrive while both slots are in
// use are dropped, so a slow panel or a fast camera never builds a queue.
#include "deck_camera.h"
#include "deck_jpeg.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_heap_caps.h>

namespace deck {

namespace {

constexpr size_t JPG_CAP = 512 * 1024;      // largest JPEG one frame may be: battery-cam cached stills measured up to ~330 KB, and a truncated JPEG decodes as partial garbage (HA ffmpeg frames run ~25 KB)
constexpr uint32_t GAP_MS = 30000;          // quiet live connection is idle not dead: battery cams stream in slow bursts (#24)
constexpr uint32_t FIRST_GRACE_MS = 30000;  // only for connections that delivered a jpeg part and then stalled mid-stream (#24)
constexpr uint32_t NO_BYTES_MS = 15000;     // 200 but no body bytes this long after the GET: frameless, abort (#24). An HA ffmpeg camera behind an RTSP bridge needs ~10 s to the first byte (spawn + probe, measured 9.7 s); 8 s killed every stream attempt just before it landed.
constexpr uint32_t NO_JPEG_MS = 15000;      // bytes flow but no image/jpeg part this long: frameless, abort (#24)
constexpr uint32_t BACKOFF_MAX_MS = 30000;  // reconnect waits 1, 2, 4 ... up to here

// Identical-frame dedup (#24): HA re-serves byte-identical pictures to sleeping battery cams.
// Task-thread only, so no lock: hash + length of the last frame delivered by deliverFrame.
uint64_t s_lastHash = 0;
size_t s_lastLen = 0;
constexpr uint32_t IDLE_EXIT_MS = 300;      // stopped this long: the task goes away
constexpr int FAIL_LIMIT = 3;               // attempts in a row with no frame before the card shows its failure state (#24)
constexpr uint32_t FAIL_RETRY_MS = 5000;    // while failing: at most one stream attempt per this long, not hammering
constexpr uint32_t STILLS_MS = 2500;        // stills fallback: fetch the proxy still this often (#24)
constexpr uint32_t STILLS_RETRY_MS = 30000; // while in stills mode: at most one stream retry per this long (#24)

// Slot states. The writer moves FREE -> WRITING -> READY (or back to FREE on a bad
// frame); the UI moves READY -> SHOWN and, when it takes the next one, SHOWN -> FREE.
enum SlotState : uint8_t { SLOT_FREE = 0, SLOT_WRITING, SLOT_READY, SLOT_SHOWN };
struct Slot {
  uint8_t* px = nullptr;
  int w = 0, h = 0;
  // Destination rect of the last frame written here (task only): a letterboxed frame
  // leaves the rest of the slot untouched, so the sink clears it when the next frame's
  // rect differs and stale pixels would show through in the bar area.
  int lx = 0, ly = 0, lw = 0, lh = 0;
  volatile uint32_t gen = 0;  // set when it became READY
  volatile uint8_t state = SLOT_FREE;
};

portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;  // slot states and the status word
SemaphoreHandle_t s_lock = nullptr;                 // source, sizes and s_stop
TaskHandle_t s_task = nullptr;                      // guarded by s_lock
CamSource s_src;                                    // guarded by s_lock
int s_w = 0, s_h = 0, s_fps = 5;                    // guarded by s_lock
volatile bool s_stop = true;                        // guarded by s_lock
volatile CamStatus s_status = CAM_IDLE;             // guarded by s_mux
int s_fails = 0;                                    // attempts in a row that delivered no frame (under s_mux)

Slot s_slot[2];                                     // states under s_mux, px stable while held
uint8_t* s_jpg = nullptr;  // one frame's JPEG while it is buffered and decoded (task only)
int s_allocW = 0, s_allocH = 0;                     // what the buffers were made for (task only)
uint32_t s_gen = 0;        // last gen handed to a READY slot (under s_mux)
int s_uiSlot = -1;         // the slot the UI holds (loop task only, under s_mux)

// jpegDecode reads a frame already buffered in PSRAM through this cursor.
struct Cursor {
  const uint8_t* p;
  size_t len, pos;
};
size_t memRead(void* ctx, uint8_t* buf, size_t n) {
  Cursor& c = *(Cursor*)ctx;
  const size_t take = min(n, c.len - c.pos);
  if (buf) memcpy(buf, c.p + c.pos, take);  // TJpgDec passes a null buffer to skip bytes
  c.pos += take;
  return take;
}

// The sink turns decoded RGB888 blocks into RGB565 rows in a frame slot. A decode
// bigger than the slot is scaled down to fit entirely inside it and centred, so the
// whole scene stays visible with black bars; nothing is ever cropped.
struct Sink {
  Slot* sl;  // the slot being written (task only): its last rect drives bar clearing
  uint8_t* px;
  int w, h;
  int offX, offY;        // where the picture starts inside the slot
  int sw, sh;            // picture size inside the slot
  int32_t stepX, stepY;  // source pixels per destination pixel, 16.16 fixed point
};

bool sinkBegin(void* ctx, int dw, int dh, int) {
  Sink& s = *(Sink*)ctx;
  // Aspect-fit: scale the whole picture as large as possible inside the slot so it is
  // never cropped and one axis touches the card edge. A wide source in this portrait
  // card fills the width and gets centered bars top and bottom, which is accepted.
  int sw, sh;
  if (dw * s.h > dh * s.w) {  // wider than the slot: width drives the scale
    sw = s.w;
    sh = (int)((long long)s.w * dh / dw);
  } else {                    // taller: height drives the scale
    sh = s.h;
    sw = (int)((long long)s.h * dw / dh);
  }
  if (sw < 1) sw = 1;
  if (sh < 1) sh = 1;
  s.sw = sw;
  s.sh = sh;
  s.offX = (s.w - sw) / 2;
  s.offY = (s.h - sh) / 2;
  // Fractional steps: every destination pixel maps to its nearest source pixel, so the
  // picture lands exactly on the slot edge instead of an integer stride leaving it short.
  s.stepX = (int32_t)(((long long)dw << 16) / sw);
  s.stepY = (int32_t)(((long long)dh << 16) / sh);
  // Bars stay black because slots are calloc-ed, but that zeroing happens once at
  // allocation and slots are reused: clear the slot when this frame rect differs from
  // the last one written here, or the previous frame would show through in the bar
  // area. Same rect means the bars were already cleared for it.
  if ((sw < s.w || sh < s.h) && (s.sl->lx != s.offX || s.sl->ly != s.offY || s.sl->lw != sw || s.sl->lh != sh))
    memset(s.px, 0, (size_t)s.w * s.h * 2);
  s.sl->lx = s.offX;
  s.sl->ly = s.offY;
  s.sl->lw = sw;
  s.sl->lh = sh;
  return true;
}

void sinkBlock(void* ctx, int x0, int y0, int x1, int y1, const uint8_t* rgb) {
  Sink& s = *(Sink*)ctx;
  const int bw = x1 - x0 + 1;
  // Invert the fixed-point mapping to find which destination rows and columns sample
  // source pixels inside this block: dy maps to row (dy * stepY) >> 16, so a row in
  // [y0, y1] needs dy in [ceil(y0 * 65536 / stepY), floor(((y1 + 1) * 65536 - 1) / stepY)].
  const int dyA = max(0, (int)((((long long)y0 << 16) + s.stepY - 1) / s.stepY));
  const int dyB = min(s.sh - 1, (int)((((long long)(y1 + 1) << 16) - 1) / s.stepY));
  const int dxA = max(0, (int)((((long long)x0 << 16) + s.stepX - 1) / s.stepX));
  const int dxB = min(s.sw - 1, (int)((((long long)(x1 + 1) << 16) - 1) / s.stepX));
  for (int dy = dyA; dy <= dyB; dy++) {
    const int sy = (int)(((long long)dy * s.stepY) >> 16);
    uint16_t* d = (uint16_t*)s.px + (size_t)(s.offY + dy) * s.w + s.offX;
    const uint8_t* src = rgb + (size_t)(sy - y0) * bw * 3;
    for (int dx = dxA; dx <= dxB; dx++) {
      const int sx = (int)(((long long)dx * s.stepX) >> 16);
      const int bx = sx - x0;  // the block buffer starts at column x0, not 0
      d[dx] = (uint16_t)((src[bx * 3] >> 3) << 11 | (src[bx * 3 + 1] >> 2) << 5 | src[bx * 3 + 2] >> 3);
    }
  }
}

void freeBuffers() {
  portENTER_CRITICAL(&s_mux);
  for (Slot& sl : s_slot) {
    sl.state = SLOT_FREE;
    sl.gen = 0;
    sl.px = nullptr;
    sl.w = sl.h = 0;
    sl.lx = sl.ly = sl.lw = sl.lh = 0;
  }
  s_uiSlot = -1;
  portEXIT_CRITICAL(&s_mux);
  heap_caps_free(s_jpg);
  s_jpg = nullptr;
  for (Slot& sl : s_slot) heap_caps_free(sl.px);
  s_allocW = s_allocH = 0;
}

bool ensureAlloc() {
  if (s_jpg && s_slot[0].px && s_allocW == s_w && s_allocH == s_h) return true;
  freeBuffers();
  const size_t bytes = (size_t)s_w * s_h * 2;
  s_jpg = (uint8_t*)heap_caps_malloc(JPG_CAP, MALLOC_CAP_SPIRAM);
  for (Slot& sl : s_slot) {
    sl.px = (uint8_t*)heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM);
    sl.w = s_w;
    sl.h = s_h;
  }
  if (!s_jpg || !s_slot[0].px || !s_slot[1].px) {
    freeBuffers();
    return false;
  }
  s_allocW = s_w;
  s_allocH = s_h;
  return true;
}

// Decode one buffered frame into a free slot. Both busy or no memory: drop it, the
// newest complete frame stays on screen meanwhile. True when the slot took it.
bool deliverFrame(const uint8_t* jpg, size_t len) {
  // FNV-1a over the part: a repeat of the last delivered frame is skipped (success kept,
  // so stream accounting stays honest) instead of burning a decode on an unchanged picture.
  uint64_t h = 1469598103934665603ULL;
  for (size_t i = 0; i < len; i++) { h ^= jpg[i]; h *= 1099511628211ULL; }
  if (len == s_lastLen && h == s_lastHash) return true;
  int si = -1;
  portENTER_CRITICAL(&s_mux);
  for (int i = 0; i < 2; i++)
    if (s_slot[i].state == SLOT_FREE && s_slot[i].px) {
      si = i;
      s_slot[i].state = SLOT_WRITING;
      break;
    }
  portEXIT_CRITICAL(&s_mux);
  if (si < 0) return false;
  Slot& sl = s_slot[si];
  Cursor cur = {jpg, len, 0};
  Sink sink = {&sl, sl.px, sl.w, sl.h, 0, 0, 1};
  const JpegSink js = {sinkBegin, sinkBlock, &sink};
  // TJpgDec picks the power-of-two scale that still covers the card: cost follows
  // the card size, not the source resolution.
  const int jrc = jpegDecode(memRead, &cur, s_w, s_h, js);
  const bool ok = jrc == JPEG_OK;
  if (ok) { s_lastHash = h; s_lastLen = len; }
  portENTER_CRITICAL(&s_mux);
  if (ok) {
    sl.gen = ++s_gen;
    sl.state = SLOT_READY;
    s_status = CAM_LIVE;
    s_fails = 0;  // a delivered frame ends any run of failures (#24)
  } else {
    sl.state = SLOT_FREE;
  }
  portEXIT_CRITICAL(&s_mux);
  return ok;
}

// The boundary from "multipart/x-mixed-replace; boundary=..."; quoted or bare.
bool parseBoundary(const String& ctype, String& out) {
  int at = -1;
  for (int i = 0; i + 9 <= (int)ctype.length(); i++)
    if (!strncasecmp(ctype.c_str() + i, "boundary=", 9)) {
      at = i + 9;
      break;
    }
  if (at < 0) return false;
  int end = ctype.length();
  for (int i = at; i < end; i++)
    if (ctype[i] == ';' || ctype[i] == '\r' || ctype[i] == '\n') {
      end = i;
      break;
    }
  out = ctype.substring(at, end);
  out.trim();
  if (out.length() >= 2 && out.startsWith("\"") && out.endsWith("\"")) out = out.substring(1, out.length() - 1);
  return out.length() > 0 && out.length() <= 96;
}

// One connection: GET the stream and read it until a stop, a gap or the server ends.
// True when at least one frame was delivered on this connection.
bool streamOnce() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  const CamSource src = s_src;
  const int fps = max(1, s_fps);
  xSemaphoreGive(s_lock);

  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(GAP_MS);
  http.setReuse(false);
  http.useHTTP10(true);  // plain body, no chunked framing
  const char* hdrs[] = {"Content-Type"};
  http.collectHeaders(hdrs, 1);
  if (src.token.length()) http.addHeader("Authorization", "Bearer " + src.token);
  bool gotFrame = false;
  if (!http.begin(client, src.url)) return false;
  const int rc = http.GET();
  WiFiClient* in = http.getStreamPtr();
  Serial.printf("[cam] %s -> %d\n", src.url.c_str(), rc);
  String boundary;
  if (rc != 200 || !in || !parseBoundary(http.header("Content-Type"), boundary)) {
    http.end();
    client.stop();
    return false;
  }

  // Length-driven framing: every part is a head naming its Content-Length followed by exactly
  // that many bytes. The boundary only marks where heads start; JPEG payloads are copied
  // straight through without scanning for the next marker (the homeassistant_espscreen design).
  // Ordinary cameras declare a bare token and send "--token"; Home Assistant declares "boundary=--x"
  // and writes exactly that, so strip leading dashes from the value then prepend "--" for both.
  int lead = 0;
  while (lead < (int)boundary.length() && boundary[lead] == '-') lead++;
  const String bline = "--" + boundary.substring(lead);
  char head[256];
  size_t blen = 0, headLen = 0, need = 0, got = 0;
  int st = 0;  // 0: hunt boundary, 1: read part head, 2: JPEG body by length, 3: skip other parts
  bool jpegPart = false;
  uint32_t lastFrame = millis(), nextDue = 0;
  // Fast failure for frameless sources (#24): a 200 that never sends body bytes, or one
  // whose parts are never image/jpeg (H.264-only multipart), is aborted early instead of
  // grinding through the full grace period.
  const uint32_t tGet = millis();
  bool gotBytes = false;  // any body byte seen since the GET returned
  int jpegParts = 0;      // complete image/jpeg parts received on this connection
  const uint32_t frameMs = 1000 / fps;
  auto feed = [&](const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n && st >= 0; i++) {
      const uint8_t b = p[i];
      if (st == 0) {
        if (b == (uint8_t)bline[blen]) {
          if (++blen == bline.length()) { st = 1; headLen = 0; }
        } else blen = 0;
      } else if (st == 1) {
        if (headLen < sizeof(head) - 1) head[headLen++] = (char)b;
        else { st = 0; blen = 0; continue; }  // oversized head: drop the part
        if (headLen >= 4 && !memcmp(head + headLen - 4, "\r\n\r\n", 4)) {
          head[headLen] = 0;
          jpegPart = false; need = 0;
          for (size_t q = 0; q + 10 <= headLen; q++)
            if (!strncasecmp(head + q, "image/jpeg", 10)) { jpegPart = true; break; }
          for (size_t q = 0; q + 15 <= headLen; q++)
            if (!strncasecmp(head + q, "content-length:", 15)) { need = strtoul(head + q + 15, nullptr, 10); break; }
          got = 0;
          st = (need > 2 && need <= JPG_CAP) ? (jpegPart ? 2 : 3) : -1;  // bad length: end the connection
        }
      } else if (st == 2) {
        s_jpg[got] = b;
        if (++got == need) {
          st = 0; blen = 0;
          jpegParts++;  // a whole image/jpeg part arrived, decoded or not (#24)
          const uint32_t now = millis();
          // The fps cap drops whole frames before the decode: work for a frame that would not be shown is wasted twice over.
          if ((int32_t)(now - nextDue) >= 0 && deliverFrame(s_jpg, need)) {
            gotFrame = true; lastFrame = now; nextDue = now + frameMs;
          }
        }
      } else {  // st == 3: audio or other part: skip it by length
        if (++got == need) { st = 0; blen = 0; }
      }
    }
  };

  uint8_t chunk[1460];
  while (!s_stop && client.connected()) {
    const int avail = in->available();
    if (avail > 0) {
      const int n = in->read(chunk, min((int)sizeof(chunk), avail));
      if (n > 0) {
        gotBytes = true;
        feed(chunk, n);
      }
    } else if (!in->connected()) {
      break;
    } else {
      vTaskDelay(pdMS_TO_TICKS(5));
    }
    // Fast failure for frameless sources (#24): no bytes at all within NO_BYTES_MS of the
    // GET, or bytes but no decodable frame within NO_JPEG_MS (H.264-only multipart, or
    // image/jpeg parts that never decode), ends the connection so a battery cam behind a
    // bridge reaches stills mode in ~10 s.
    if (!gotFrame && (int32_t)(millis() - tGet) > (int32_t)(gotBytes ? NO_JPEG_MS : NO_BYTES_MS)) {
      Serial.printf("[cam] fast-fail bytes=%d jpeg-parts=%d\n", gotBytes, jpegParts);
      break;
    }
    // The read-gap watchdog counts frames, not bytes: a stalled stream that still
    // dribbles headers must reconnect too. FIRST_GRACE_MS now only applies once this
    // connection has delivered at least one jpeg part (#24).
    const uint32_t gapMs = gotFrame ? GAP_MS : FIRST_GRACE_MS;
    if ((int32_t)(millis() - lastFrame) > (int32_t)gapMs) {
      Serial.printf("[cam] frame gap over, jpeg-parts=%d\n", jpegParts);
      break;
    }
  }
  http.end();
  client.stop();
  return gotFrame;
}

// One plain HTTP GET of the proxy still into s_jpg, delivered through the same slot
// pipeline as a stream frame (#24). True when a JPEG arrived and a slot took it.
bool fetchStill() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  const CamSource src = s_src;
  xSemaphoreGive(s_lock);

  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(GAP_MS);
  http.setReuse(false);
  if (src.token.length()) http.addHeader("Authorization", "Bearer " + src.token);
  bool ok = false;
  if (!http.begin(client, src.stillUrl)) return false;
  const int rc = http.GET();
  WiFiClient* in = http.getStreamPtr();
  size_t len = 0;
  if (rc == 200 && in) {
    const long total = http.getSize();  // -1 when chunked or unknown: read to EOF instead
    // A body bigger than the frame buffer can only arrive cut short, and TJpgDec turns a
    // truncated scan into half an image of gray blocks, so refuse it before reading.
    static long s_lastTooBig = 0;  // one line per size change, not one per still poll
    if (total > (long)JPG_CAP) {
      if (total != s_lastTooBig) {
        Serial.printf("[cam] still image too big %ld\n", total);
        s_lastTooBig = total;
      }
    } else {
      const uint32_t t0 = millis();
      bool cleanEnd = false;  // unknown length: only the server closing means the body ended whole
      while ((total < 0 || (long)len < total) && len < JPG_CAP && !s_stop) {  // the whole body, bounded by the frame buffer
        const int avail = in->available();
        if (avail > 0) {
          const int n = in->read(s_jpg + len, min((int)(JPG_CAP - len), avail));
          if (n <= 0) break;
          len += (size_t)n;
        } else if (!in->connected()) {
          cleanEnd = true;
          break;
        } else {
          vTaskDelay(pdMS_TO_TICKS(5));
        }
        // Bounded wait: a still that never starts or stalls mid-body must not hang the task.
        if ((int32_t)(millis() - t0) > (int32_t)(len ? GAP_MS * 4 : NO_BYTES_MS)) break;
      }
      // Never deliver a truncated frame: with a declared length it must have arrived in full;
      // an unknown-length body counts as whole only when the server closed the connection.
      const bool complete = total >= 0 ? (long)len >= total : cleanEnd;
      ok = complete && len > 2 && deliverFrame(s_jpg, len);
    }
  }
  http.end();
  client.stop();
  return ok;
}

// Ask Home Assistant to wake a sleeping camera (#24): battery cams behind bridges only
// stream after an explicit wake, and the proxy re-serves cached frames forever otherwise.
// One POST per card session; entities without turn_on answer 400 and nothing else changes.
void wakeCamera() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  const CamSource src = s_src;
  xSemaphoreGive(s_lock);
  if (!src.entity.length()) return;
  // The services endpoint shares the proxy origin: cut the API path off the still URL.
  const int cut = src.stillUrl.indexOf("/api/");
  if (cut < 0) return;
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(3000);
  http.setTimeout(5000);
  http.addHeader("Content-Type", "application/json");
  if (src.token.length()) http.addHeader("Authorization", "Bearer " + src.token);
  if (!http.begin(client, src.stillUrl.substring(0, cut) + "/api/services/camera/turn_on")) return;
  const int rc = http.POST("{\"entity_id\":\"" + src.entity + "\"}");
  Serial.printf("[cam] wake -> %d\n", rc);
  http.end();
  client.stop();
}

void task(void*) {
  uint32_t stoppedSince = 0, backoff = 1000;
  for (;;) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool stop = s_stop;
    xSemaphoreGive(s_lock);
    if (stop) {
      // A card closed and reopened within a moment reuses the task and its buffers.
      if (!stoppedSince) stoppedSince = millis();
      else if (millis() - stoppedSince >= IDLE_EXIT_MS) break;
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    stoppedSince = 0;
    backoff = 1000;
    if (WiFi.status() != WL_CONNECTED || !ensureAlloc()) {
      portENTER_CRITICAL(&s_mux);
      s_status = CAM_CONNECTING;
      s_fails++;  // no stream possible this round either: counts toward the card's failure state (#24)
      portEXIT_CRITICAL(&s_mux);
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }
    // A cached picture shows within seconds while the stream negotiates (#24): one
    // best-effort still before the first stream attempt of a fresh card session. Failure
    // is ignored and CAM_STILLS is not set here: status stays as-is until the stream
    // attempt resolves (deliverFrame already makes the frame render).
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool haveStill = s_src.stillUrl.length() > 0;
    xSemaphoreGive(s_lock);
    wakeCamera();  // ask for a wake once per card session before negotiating (#24)
    if (haveStill) fetchStill();
    bool everLive = false;
    for (;;) {
      xSemaphoreTake(s_lock, portMAX_DELAY);
      const bool stopNow = s_stop;
      xSemaphoreGive(s_lock);
      if (stopNow) break;
      portENTER_CRITICAL(&s_mux);
      s_status = everLive ? CAM_STALLED : CAM_CONNECTING;
      portEXIT_CRITICAL(&s_mux);
      if (streamOnce()) {
        everLive = true;
        backoff = 1000;
      } else {
        portENTER_CRITICAL(&s_mux);
        s_fails++;  // this connection delivered no frame (#24)
        portEXIT_CRITICAL(&s_mux);
      }
      // Stills fallback (#24): engages after ONE failed stream attempt, not three, so a
      // picture can reach the screen before the card idle-closes; serve a periodic still
      // through the same slot pipeline while stream retries go on at most once per
      // STILLS_RETRY_MS. A delivered frame (still or stream) clears s_fails; only three
      // failed stills in a row with the stream also down give up and let the card show
      // its failure state (#24).
      portENTER_CRITICAL(&s_mux);
      const bool enterStills = s_fails >= 1;
      portEXIT_CRITICAL(&s_mux);
      if (enterStills) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        const bool canStills = s_src.stillUrl.length() > 0;
        xSemaphoreGive(s_lock);
        if (canStills) {
          Serial.println("[cam] stream failing, stills mode");
          uint32_t nextStill = millis(), nextTry = millis() + STILLS_RETRY_MS;
          int stillFails = 0;
          for (;;) {
            // s_stop is checked between every attempt: closing the card stops at once.
            xSemaphoreTake(s_lock, portMAX_DELAY);
            const bool stopNow = s_stop;
            xSemaphoreGive(s_lock);
            if (stopNow) break;
            const uint32_t now = millis();
            if ((int32_t)(now - nextTry) >= 0) {
              nextTry = now + STILLS_RETRY_MS;
              portENTER_CRITICAL(&s_mux);
              s_status = everLive ? CAM_STALLED : CAM_CONNECTING;
              portEXIT_CRITICAL(&s_mux);
              if (streamOnce()) {  // the stream delivers frames again: leave stills mode (#24)
                everLive = true;
                backoff = 1000;
                break;
              }
            }
            if ((int32_t)(now - nextStill) >= 0) {
              nextStill = now + STILLS_MS;
              if (fetchStill()) {
                stillFails = 0;
                portENTER_CRITICAL(&s_mux);
                s_status = CAM_STILLS;  // deliverFrame already reset s_fails (#24)
                portEXIT_CRITICAL(&s_mux);
              } else if (++stillFails >= FAIL_LIMIT) {
                portENTER_CRITICAL(&s_mux);
                s_fails = FAIL_LIMIT;   // both paths dead: back to the failure label (#24)
                s_status = CAM_STALLED;
                portEXIT_CRITICAL(&s_mux);
                break;
              }
            }
            vTaskDelay(pdMS_TO_TICKS(50));
          }
        }
      }
      uint32_t wait = backoff;
      backoff = min(backoff * 2, BACKOFF_MAX_MS);
      // Failing repeatedly: at most one attempt per FAIL_RETRY_MS instead of hammering.
      if (camStreamFailing()) wait = max(wait, FAIL_RETRY_MS);
      const uint32_t until = millis() + wait;
      while ((int32_t)(millis() - until) < 0) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        const bool stopNow = s_stop;
        xSemaphoreGive(s_lock);
        if (stopNow) break;
        vTaskDelay(pdMS_TO_TICKS(50));
      }
    }
    // Buffers stay allocated for the next card open: freeing them here made every
    // reopen a fresh ~1 MB PSRAM gamble on a nearly-full heap, and ensureAlloc has no
    // way to retry past failure. Dimension changes still realloc via ensureAlloc.
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_task = nullptr;
  xSemaphoreGive(s_lock);
  portENTER_CRITICAL(&s_mux);
  s_status = CAM_IDLE;
  portEXIT_CRITICAL(&s_mux);
  vTaskDelete(nullptr);
}

}  // namespace

bool camStart(const CamSource& src, int targetW, int targetH, int maxFps) {
  if (targetW < 16 || targetH < 16 || !src.url.length()) return false;
  if (!s_lock) s_lock = xSemaphoreCreateMutex();
  if (!s_lock) return false;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_src = src;
  s_w = targetW;
  s_h = targetH;
  s_fps = constrain(maxFps, 1, 15);
  s_stop = false;
  s_lastLen = 0;  // fresh session: render the first frame even if it repeats the last one (#24)
  bool created = true;
  if (!s_task) {
    // Stack in PSRAM: this task never touches flash (NVS, LittleFS).
    created = xTaskCreatePinnedToCoreWithCaps(task, "deck_cam", 8192, nullptr, 2, &s_task, 0,
                                              MALLOC_CAP_SPIRAM) == pdPASS;
  }
  xSemaphoreGive(s_lock);
  if (!created) return false;
  portENTER_CRITICAL(&s_mux);
  s_status = CAM_CONNECTING;
  s_fails = 0;  // a fresh card open starts its failure count clean (#24)
  portEXIT_CRITICAL(&s_mux);
  return true;
}

void camStop() {
  if (!s_lock) return;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_stop = true;
  xSemaphoreGive(s_lock);
}

const uint8_t* camLatestFrame(int& w, int& h, uint32_t& gen) {
  const uint8_t* out = nullptr;
  w = h = 0;
  gen = 0;
  portENTER_CRITICAL(&s_mux);
  int best = -1;
  for (int i = 0; i < 2; i++)
    if (s_slot[i].state == SLOT_READY && s_slot[i].px &&
        (best < 0 || (int32_t)(s_slot[i].gen - s_slot[best].gen) > 0))
      best = i;
  // The frame on screen is freed only once a newer one replaces it, so the card can
  // keep showing the last good frame through a stall.
  if (best >= 0) {
    if (s_uiSlot >= 0 && s_uiSlot != best && s_slot[s_uiSlot].state == SLOT_SHOWN) s_slot[s_uiSlot].state = SLOT_FREE;
    s_slot[best].state = SLOT_SHOWN;
    s_uiSlot = best;
  }
  if (s_uiSlot >= 0 && s_slot[s_uiSlot].state == SLOT_SHOWN) {
    out = s_slot[s_uiSlot].px;
    w = s_slot[s_uiSlot].w;
    h = s_slot[s_uiSlot].h;
    gen = s_slot[s_uiSlot].gen;
  }
  portEXIT_CRITICAL(&s_mux);
  return out;
}

CamStatus camStatus() {
  CamStatus s;
  portENTER_CRITICAL(&s_mux);
  s = s_status;
  portEXIT_CRITICAL(&s_mux);
  return s;
}

bool camStreamFailing() {
  portENTER_CRITICAL(&s_mux);
  const bool failing = s_fails >= FAIL_LIMIT;
  portEXIT_CRITICAL(&s_mux);
  return failing;
}

}  // namespace deck
