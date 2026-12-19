// MJPEG stream client for the camera card (#24). A worker task reads one
// multipart/x-mixed-replace stream, decodes each frame into a PSRAM slot and lets the
// UI flip to it; frames that arrive while both slots are in use are dropped.
#include "deck_camera.h"
#include "deck_jpeg.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <atomic>
#include <esp_heap_caps.h>

namespace deck {

namespace {

constexpr size_t JPG_CAP = 512 * 1024;      // largest JPEG one frame may be; the buffer grows up to it on demand
constexpr size_t JPG_STEP = 32 * 1024;
// Left free while a card is open, for the rest of the deck and the decoder's work
// memory (the P4 path takes a 256 KB chunk per file).
#if SOC_JPEG_CODEC_SUPPORTED
constexpr size_t PSRAM_RESERVE = 640 * 1024;
#else
constexpr size_t PSRAM_RESERVE = 96 * 1024;
#endif
constexpr uint32_t GAP_MS = 10000;          // no frame for this long on a live connection: reconnect, then stills
constexpr uint32_t PROVE_MS = 5000;         // a stream that keeps repeating its first picture this long is not live
constexpr uint32_t STILL_MS = 10000;        // a still must start, and then finish, within this long
constexpr uint32_t NO_BYTES_MS = 15000;     // 200 but no frame this long after the GET: give up (an HA ffmpeg camera needs ~10 s)
constexpr uint32_t BACKOFF_MAX_MS = 30000;  // reconnect waits 1, 2, 4 ... up to here
constexpr int FAIL_LIMIT = 3;               // attempts in a row with no frame before the card shows its failure state
constexpr uint32_t FAIL_RETRY_MS = 5000;    // while failing: at most one stream attempt per this long
constexpr uint32_t STILLS_MS = 1000;        // stills: the pause after a new picture
constexpr uint32_t STILLS_SAME_MS = 2500;   // and after one that repeats the last (a sleeping battery camera)
constexpr uint32_t STILLS_RETRY_MS = 30000; // first stream retry while in stills mode, then twice as long each time
constexpr uint32_t STILLS_RETRY_MAX_MS = 240000;

// Slot states. The worker moves FREE -> WRITING -> READY (or back to FREE); the UI
// moves READY -> SHOWN and, when it takes the next one, SHOWN -> FREE. The worker may
// touch px and cap only while the slot is FREE or WRITING.
enum SlotState : uint8_t { SLOT_FREE = 0, SLOT_WRITING, SLOT_READY, SLOT_SHOWN };
struct Slot {
  uint8_t* px[CAM_STRIPS] = {};
  size_t cap = 0;     // bytes allocated for each strip
  int w = 0, h = 0;   // the picture in it, no bars
  int stripH = 0;
  uint32_t gen = 0;   // set when it became READY
  uint8_t state = SLOT_FREE;
};

// One open card. The worker keeps its own copy; a changed s_session ends it.
struct Session {
  CamSource src;
  int w = 0, h = 0, fps = 5;
  uint32_t id = 0;
};

portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;  // slots' states, s_session and the status
SemaphoreHandle_t s_lock = nullptr;                 // s_want and s_active
TaskHandle_t s_task = nullptr;                      // UI task only; sleeps between cards, never deleted
Session s_want;                                     // guarded by s_lock
bool s_active = false;                              // guarded by s_lock
uint32_t s_session = 0;                             // under s_mux: changes on every start and stop
CamStatus s_status = CAM_IDLE;                      // under s_mux
int s_fails = 0;                                    // under s_mux: attempts in a row with no frame
Slot s_slot[2];                                     // states under s_mux
uint32_t s_gen = 0;                                 // under s_mux: last gen handed out
int s_uiSlot = -1;                                  // under s_mux: the slot the UI holds

// Worker only.
uint8_t* s_jpg = nullptr;  // one frame's JPEG
size_t s_jpgCap = 0;
int s_shrink = 4;          // quarters of the card size the picture gets; less when PSRAM is short
std::atomic<bool> s_holding{false};  // a session has, or may take, the buffers
uint64_t s_lastHash = 0;   // the last frame delivered: HA repeats pictures of sleeping cameras
size_t s_lastLen = 0;      // 0: no picture in this session yet
String s_stillQuery;       // asks HA for a smaller still, once the full one proved too big

bool current(uint32_t id) {
  portENTER_CRITICAL(&s_mux);
  const bool yes = s_session == id;
  portEXIT_CRITICAL(&s_mux);
  return yes;
}

void setStatus(uint32_t id, CamStatus st) {
  portENTER_CRITICAL(&s_mux);
  if (s_session == id) s_status = st;
  portEXIT_CRITICAL(&s_mux);
}

void addFail(uint32_t id) {
  portENTER_CRITICAL(&s_mux);
  if (s_session == id) s_fails++;
  portEXIT_CRITICAL(&s_mux);
}

// A new session: frames of the old one are void. The UI has let go of its picture.
uint32_t nextSession(CamStatus st) {
  portENTER_CRITICAL(&s_mux);
  const uint32_t id = ++s_session;
  s_status = st;
  s_fails = 0;
  s_uiSlot = -1;
  for (Slot& sl : s_slot)
    if (sl.state == SLOT_READY || sl.state == SLOT_SHOWN) sl.state = SLOT_FREE;
  portEXIT_CRITICAL(&s_mux);
  return id;
}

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

// The sink resamples decoded RGB888 blocks into the slot's RGB565 picture, nearest pixel.
struct Sink {
  uint8_t* const* px;
  int w, h, stripH;
  int32_t stepX, stepY;  // source pixels per destination pixel, 16.16 fixed point
};

bool sinkBegin(void* ctx, int dw, int dh, int) {
  Sink& s = *(Sink*)ctx;
  s.stepX = (int32_t)(((long long)dw << 16) / s.w);
  s.stepY = (int32_t)(((long long)dh << 16) / s.h);
  return s.stepX > 0 && s.stepY > 0;
}

void sinkBlock(void* ctx, int x0, int y0, int x1, int y1, const uint8_t* rgb) {
  Sink& s = *(Sink*)ctx;
  const int bw = x1 - x0 + 1;
  // Destination row dy shows source row (dy * stepY) >> 16: the rows and columns
  // whose source pixel lies in this block.
  const int dyA = (int)((((long long)y0 << 16) + s.stepY - 1) / s.stepY);
  const int dyB = min(s.h - 1, (int)((((long long)(y1 + 1) << 16) - 1) / s.stepY));
  const int dxA = (int)((((long long)x0 << 16) + s.stepX - 1) / s.stepX);
  const int dxB = min(s.w - 1, (int)((((long long)(x1 + 1) << 16) - 1) / s.stepX));
  for (int dy = dyA; dy <= dyB; dy++) {
    const int sy = (int)(((long long)dy * s.stepY) >> 16);
    uint16_t* d = (uint16_t*)s.px[dy / s.stripH] + (size_t)(dy % s.stripH) * s.w;
    const uint8_t* src = rgb + (size_t)(sy - y0) * bw * 3;
    for (int dx = dxA; dx <= dxB; dx++) {
      const uint8_t* p = src + ((int)(((long long)dx * s.stepX) >> 16) - x0) * 3;
      d[dx] = (uint16_t)((p[0] >> 3) << 11 | (p[1] >> 2) << 5 | p[2] >> 3);
    }
  }
}

size_t psramFree() { return heap_caps_get_free_size(MALLOC_CAP_SPIRAM); }

void dropSlot(Slot& sl) {
  for (uint8_t*& p : sl.px) {
    heap_caps_free(p);
    p = nullptr;
  }
  sl.cap = 0;
}

// bytes: for each strip.
bool takeSlot(Slot& sl, size_t bytes) {
  for (uint8_t*& p : sl.px)
    if (!(p = (uint8_t*)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM))) {
      dropSlot(sl);
      return false;
    }
  sl.cap = bytes;
  return true;
}

// Between sessions, when no slot is READY or SHOWN.
void freeBuffers() {
  heap_caps_free(s_jpg);
  s_jpg = nullptr;
  s_jpgCap = 0;
  for (Slot& sl : s_slot) dropSlot(sl);
}

// Room for n JPEG bytes; the bytes already there are kept.
bool growJpg(size_t n) {
  if (n <= s_jpgCap) return true;
  if (n > JPG_CAP) return false;
  const size_t cap = min(JPG_CAP, (n + JPG_STEP - 1) / JPG_STEP * JPG_STEP);
  if (psramFree() < cap + PSRAM_RESERVE) return false;
  uint8_t* p = (uint8_t*)heap_caps_realloc(s_jpg, cap, MALLOC_CAP_SPIRAM);
  if (!p) return false;
  s_jpg = p;
  s_jpgCap = cap;
  return true;
}

// Width and height from the frame header of a JPEG.
bool jpegSize(const uint8_t* p, size_t n, int& w, int& h) {
  for (size_t i = 2; i + 9 < n && p[i] == 0xFF;) {
    const uint8_t m = p[i + 1];
    if (m == 0xFF) { i++; continue; }  // fill byte
    if (m >= 0xC0 && m <= 0xC2) {
      h = p[i + 5] << 8 | p[i + 6];
      w = p[i + 7] << 8 | p[i + 8];
      return w > 0 && h > 0;
    }
    if (m == 0xDA) break;
    i += 2 + (p[i + 2] << 8 | p[i + 3]);
  }
  return false;
}

// Sizes a slot this task holds for a srcW x srcH picture fitted into the card. With
// too little PSRAM for both slots the picture gets smaller, for the rest of the session.
// A free second slot is taken along: its block may be gone by the next picture, and the
// picture would shrink on screen.
bool fitSlot(Slot& sl, const Session& ses, int srcW, int srcH) {
  for (; s_shrink >= 2; s_shrink--) {
    const int boxW = ses.w * s_shrink / 4, boxH = ses.h * s_shrink / 4;
    const bool wide = (long long)srcW * boxH > (long long)srcH * boxW;
    const int w = wide ? boxW : max(1, (int)((long long)boxH * srcW / srcH));
    const int h = wide ? max(1, (int)((long long)boxW * srcH / srcW)) : boxH;
    const int stripH = (h + CAM_STRIPS - 1) / CAM_STRIPS;
    const size_t bytes = (size_t)w * stripH * 2;
    if (sl.cap < bytes) {
      size_t missing = 0;
      for (const Slot& o : s_slot)
        if (o.cap < bytes) missing += (bytes - o.cap) * CAM_STRIPS;
      if (psramFree() < missing + PSRAM_RESERVE) continue;
      Slot& other = s_slot[&sl == &s_slot[0] ? 1 : 0];
      portENTER_CRITICAL(&s_mux);
      const bool both = other.state == SLOT_FREE && other.cap < bytes;
      portEXIT_CRITICAL(&s_mux);
      dropSlot(sl);
      if (both) dropSlot(other);
      if (!takeSlot(sl, bytes) || (both && !takeSlot(other, bytes))) {
        dropSlot(sl);
        continue;
      }
    }
    sl.w = w;
    sl.h = h;
    sl.stripH = stripH;
    return true;
  }
  s_shrink = 2;  // the next frame tries the smallest size again
  return false;
}

uint64_t jpgHash(const uint8_t* jpg, size_t len) {
  uint64_t hash = 1469598103934665603ULL;  // FNV-1a
  for (size_t i = 0; i < len; i++) { hash ^= jpg[i]; hash *= 1099511628211ULL; }
  return hash;
}

// Decode one buffered frame into a free slot. Both busy or no memory: drop it. True
// when the slot took it, or when it repeats the frame already delivered.
bool deliverFrame(const Session& ses, const uint8_t* jpg, size_t len) {
  const uint64_t hash = jpgHash(jpg, len);
  if (len == s_lastLen && hash == s_lastHash) return true;
  int srcW, srcH;
  if (!jpegSize(jpg, len, srcW, srcH)) return false;
  Slot* sl = nullptr;
  portENTER_CRITICAL(&s_mux);
  for (Slot& o : s_slot)
    if (o.state == SLOT_FREE) {
      sl = &o;
      sl->state = SLOT_WRITING;
      break;
    }
  portEXIT_CRITICAL(&s_mux);
  if (!sl) return false;
  bool ok = false;
  if (fitSlot(*sl, ses, srcW, srcH)) {
    Cursor cur = {jpg, len, 0};
    Sink sink = {sl->px, sl->w, sl->h, sl->stripH, 0, 0};
    const JpegSink js = {sinkBegin, sinkBlock, &sink};
    // A picture smaller than the card is scaled up, so it asks for no more than its own size.
    ok = jpegDecode(memRead, &cur, min(sl->w, srcW), min(sl->h, srcH), js, PSRAM_RESERVE) == JPEG_OK;
  }
  if (ok) { s_lastHash = hash; s_lastLen = len; }
  portENTER_CRITICAL(&s_mux);
  if (s_session != ses.id) ok = false;  // the card closed meanwhile
  if (ok) {
    sl->gen = ++s_gen;
    sl->state = SLOT_READY;
    s_status = CAM_LIVE;
    s_fails = 0;
  } else {
    sl->state = SLOT_FREE;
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

// One connection: GET the stream and read it until the session ends, a gap or the
// server ends it. True when at least one frame was delivered.
bool streamOnce(const Session& ses) {
  const CamSource& src = ses.src;
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(NO_BYTES_MS);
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
  uint32_t lastFrame = millis(), nextDue = lastFrame;
  const uint32_t tGet = millis();
  int jpegParts = 0;      // complete image/jpeg parts received on this connection
  const uint32_t frameMs = 1000 / ses.fps;
  // With a still on screen the stream takes over once its picture changes: for a camera it
  // cannot stream, Home Assistant repeats a placeholder.
  bool proven = !s_lastLen;
  uint64_t firstHash = 0;
  uint32_t firstMs = 0;
  auto provenBy = [&](size_t len) {
    const uint64_t hash = jpgHash(s_jpg, len);
    if (!firstHash) { firstHash = hash; firstMs = millis(); }
    return hash != firstHash;
  };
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
          if (need <= 2 || need > JPG_CAP) st = -1;  // bad length: end the connection
          else st = jpegPart && growJpg(need) ? 2 : 3;  // no memory for it: skip the part
        }
      } else if (st == 2) {
        s_jpg[got] = b;
        if (++got == need) {
          st = 0; blen = 0;
          jpegParts++;  // a whole image/jpeg part arrived, decoded or not (#24)
          const uint32_t now = millis();
          const uint64_t shown = s_lastHash;
          // The fps cap drops whole frames before the decode: work for a frame that would not be shown is wasted twice over.
          if ((int32_t)(now - nextDue) >= 0 && (proven = proven || provenBy(need)) && deliverFrame(ses, s_jpg, need)) {
            if (!gotFrame || s_lastHash != shown) lastFrame = now;  // a picture repeated for GAP_MS is no live stream
            gotFrame = true; nextDue = now + frameMs;
          }
        }
      } else {  // st == 3: audio or other part: skip it by length
        if (++got == need) { st = 0; blen = 0; }
      }
    }
  };

  uint8_t chunk[1460];
  while (st >= 0 && client.connected() && current(ses.id)) {
    const int avail = in->available();
    if (avail > 0) {
      const int n = in->read(chunk, min((int)sizeof(chunk), avail));
      if (n > 0) feed(chunk, n);
    } else if (!in->connected()) {
      break;
    } else {
      vTaskDelay(pdMS_TO_TICKS(5));
    }
    // Counts frames, not bytes: a source that only sends headers, or parts that never
    // decode, ends here too and the stills take over.
    const uint32_t now = millis();
    if (gotFrame ? now - lastFrame > GAP_MS
                 : now - tGet > NO_BYTES_MS || (!proven && firstHash && now - firstMs > PROVE_MS)) {
      Serial.printf("[cam] no frame, jpeg-parts=%d\n", jpegParts);
      break;
    }
  }
  http.end();
  client.stop();
  return gotFrame;
}

// The still is too big for the buffer: the next one is asked for at the size the card
// shows. In the picture's own shape, as some cameras stretch to what they are asked for.
bool askSmallerStill(const Session& ses, int srcW, int srcH) {
  if (s_stillQuery.length()) return false;  // already smaller, and still too big
  const bool wide = (long long)srcW * ses.h > (long long)srcH * ses.w;
  const int w = wide ? ses.w : max(1, (int)((long long)ses.h * srcW / srcH));
  const int h = wide ? max(1, (int)((long long)ses.w * srcH / srcW)) : ses.h;
  if (w >= srcW || h >= srcH) return false;
  s_stillQuery = "?width=" + String(w) + "&height=" + String(h);
  Serial.printf("[cam] still is %dx%d, asking for %dx%d\n", srcW, srcH, w, h);
  return true;
}

// One GET of the proxy still, delivered like a stream frame.
bool fetchStill(const Session& ses) {
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(STILL_MS);
  http.setReuse(false);
  http.useHTTP10(true);  // plain body, no chunked framing
  if (ses.src.token.length()) http.addHeader("Authorization", "Bearer " + ses.src.token);
  if (!http.begin(client, ses.src.stillUrl + s_stillQuery)) return false;
  const int rc = http.GET();
  WiFiClient* in = http.getStreamPtr();
  bool ok = false, smaller = false;
  if (rc == 200 && in) {
    long total = http.getSize();  // -1: unknown, the body ends with the connection
    const bool tooBig = total > 0 && !growJpg(total);
    if (tooBig) {
      Serial.printf("[cam] no room for a still of %ld bytes\n", total);
      total = min(total, (long)JPG_STEP);  // only its start, for the size in the header
    }
    size_t len = 0;
    bool whole = false;
    const uint32_t t0 = millis();
    if (total < 0 || growJpg(total)) {
      while (millis() - t0 < STILL_MS && current(ses.id)) {
        if (total >= 0 && (long)len >= total) { whole = true; break; }
        const int avail = in->available();
        if (avail > 0) {
          if (total < 0 && len == s_jpgCap && !growJpg(len + 1)) break;
          const size_t room = (total >= 0 ? (size_t)total : s_jpgCap) - len;
          const int n = in->read(s_jpg + len, min((int)room, avail));
          if (n <= 0) break;
          len += (size_t)n;
        } else if (!in->connected()) {
          whole = total < 0;
          break;
        } else {
          vTaskDelay(pdMS_TO_TICKS(5));
        }
      }
    }
    int srcW, srcH;
    if (tooBig) smaller = whole && jpegSize(s_jpg, len, srcW, srcH) && askSmallerStill(ses, srcW, srcH);
    // A cut JPEG decodes as half a picture of gray blocks: only whole ones.
    else ok = whole && len > 2 && deliverFrame(ses, s_jpg, len);
  }
  http.end();
  client.stop();
  return smaller && current(ses.id) ? fetchStill(ses) : ok;  // once: the query is set now
}

// Sleeps ms, less when the session ends.
void pause(uint32_t id, uint32_t ms) {
  for (const uint32_t t0 = millis(); millis() - t0 < ms && current(id);) vTaskDelay(pdMS_TO_TICKS(50));
}

// Stills while the stream gives nothing, with a stream retry now and then. True when
// the stream is back.
bool stillsMode(const Session& ses, bool everLive) {
  Serial.println("[cam] stream failing, stills mode");
  uint32_t lastTry = millis(), retryMs = STILLS_RETRY_MS;
  int stillFails = 0;
  while (current(ses.id)) {
    if (millis() - lastTry >= retryMs) {
      setStatus(ses.id, everLive ? CAM_STALLED : CAM_CONNECTING);
      if (streamOnce(ses)) return true;
      if (!current(ses.id)) return false;
      lastTry = millis();
      retryMs = min(retryMs * 2, STILLS_RETRY_MAX_MS);
    }
    const uint64_t shown = s_lastHash;
    if (fetchStill(ses)) {
      stillFails = 0;
    } else if (++stillFails >= FAIL_LIMIT) {
      portENTER_CRITICAL(&s_mux);
      if (s_session == ses.id) {
        s_fails = FAIL_LIMIT;  // both ways dead: the card shows its failure label
        s_status = CAM_STALLED;
      }
      portEXIT_CRITICAL(&s_mux);
      return false;
    }
    pause(ses.id, s_lastHash != shown ? STILLS_MS : STILLS_SAME_MS);
  }
  return false;
}

void runSession(const Session& ses) {
  s_lastLen = 0;  // the first frame counts even when it repeats the last card's
  s_shrink = 4;
  s_stillQuery = "";
  while (WiFi.status() != WL_CONNECTED) {
    addFail(ses.id);
    pause(ses.id, 1000);
    if (!current(ses.id)) return;
  }

  // A still shows within seconds while the stream negotiates.
  if (ses.src.stillUrl.length() && current(ses.id)) fetchStill(ses);
  bool everLive = false;
  uint32_t backoff = 1000;
  while (current(ses.id)) {
    setStatus(ses.id, everLive ? CAM_STALLED : CAM_CONNECTING);
    bool live = streamOnce(ses);
    if (!live) {
      addFail(ses.id);
      if (ses.src.stillUrl.length()) live = stillsMode(ses, everLive);
    }
    if (live) {
      everLive = true;
      backoff = 1000;
    }
    pause(ses.id, camStreamFailing() ? max(backoff, FAIL_RETRY_MS) : backoff);
    backoff = min(backoff * 2, BACKOFF_MAX_MS);
  }
}

// Sleeps between cards instead of ending: a task with its stack in PSRAM cannot delete itself.
void task(void*) {
  for (;;) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool active = s_active;
    Session ses;
    if (active) ses = s_want;
    else s_holding = false;
    xSemaphoreGive(s_lock);
    if (!active) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    if (current(ses.id)) runSession(ses);
    freeBuffers();
  }
}

}  // namespace

bool camStart(const CamSource& src, int targetW, int targetH, int maxFps) {
  if (targetW < 16 || targetH < 16 || !src.url.length()) return false;
  if (!s_lock) s_lock = xSemaphoreCreateMutex();
  if (!s_lock) return false;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_want.src = src;
  s_want.w = targetW;
  s_want.h = targetH;
  s_want.fps = constrain(maxFps, 1, 15);
  s_want.id = nextSession(CAM_CONNECTING);
  s_active = true;
  s_holding = true;
  xSemaphoreGive(s_lock);
  // Stack in PSRAM: this task never touches flash (NVS, LittleFS).
  if (!s_task && xTaskCreatePinnedToCoreWithCaps(task, "deck_cam", 8192, nullptr, 2, &s_task, 0, MALLOC_CAP_SPIRAM) != pdPASS) {
    s_task = nullptr;
    camStop();
    s_holding = false;
    return false;
  }
  xTaskNotifyGive(s_task);
  return true;
}

void camStop() {
  if (!s_lock) return;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  if (s_active) {
    s_active = false;
    s_want.src = CamSource();  // no token kept past the card
    nextSession(CAM_IDLE);
  }
  xSemaphoreGive(s_lock);
}

void camWaitFree(uint32_t ms) {
  for (const uint32_t t0 = millis(); s_holding && millis() - t0 < ms;) vTaskDelay(pdMS_TO_TICKS(10));
}

bool camLatestFrame(CamFrame& out) {
  out = CamFrame();
  portENTER_CRITICAL(&s_mux);
  int best = -1;
  for (int i = 0; i < 2; i++)
    if (s_slot[i].state == SLOT_READY && (best < 0 || (int32_t)(s_slot[i].gen - s_slot[best].gen) > 0)) best = i;
  // The frame on screen is given back only for a newer one, so the card keeps the last
  // good picture through a stall. An older READY one is dropped, never shown late.
  if (best >= 0) {
    for (Slot& sl : s_slot)
      if (sl.state == SLOT_SHOWN || sl.state == SLOT_READY) sl.state = SLOT_FREE;
    s_slot[best].state = SLOT_SHOWN;
    s_uiSlot = best;
  }
  if (s_uiSlot >= 0) {
    const Slot& sl = s_slot[s_uiSlot];
    for (int i = 0; i < CAM_STRIPS; i++) out.strip[i] = sl.px[i];
    out.w = sl.w;
    out.h = sl.h;
    out.stripH = sl.stripH;
    out.gen = sl.gen;
  }
  portEXIT_CRITICAL(&s_mux);
  return out.w > 0;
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
