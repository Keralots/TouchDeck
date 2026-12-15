#include "audio_say.h"
#include "audio.h"
#include "deck_ha.h"
#include "psram_json.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <algorithm>
#include <deque>

namespace {

constexpr uint32_t RATE = 16000;  // asked of Home Assistant; the WAV header decides
constexpr size_t QUEUE_MAX = 3;
constexpr size_t MAX_BYTES = 40 * RATE * 2;  // a longer reply is cut at about 40 s
constexpr size_t FIRST_ALLOC = 64 * 1024;
constexpr size_t READ_CHUNK = 4096;
constexpr uint32_t IDLE_MS = 3000;  // a kept-alive socket never reports the end
// Longer than the longest clip (40 s at 16 kHz is 80 s at 8 kHz), so the one before
// it can finish; an agent session may not.
constexpr uint32_t QUEUE_WAIT_MS = 120000;

struct Job {
  String text;
  uint8_t vol;
  uint32_t credGen;  // the Home Assistant settings it was sent for
};

SemaphoreHandle_t s_lock = nullptr;
std::deque<Job> s_jobs;
TaskHandle_t s_task = nullptr;
String s_lastErr;  // under s_lock
volatile uint32_t s_spoken = 0, s_fetchMs = 0, s_bytes = 0;

void setError(const String& e) {
  if (e.length()) Serial.printf("say: %s\n", e.c_str());
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_lastErr = e;
  xSemaphoreGive(s_lock);
}

bool takeJob(Job& j) {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  const bool have = !s_jobs.empty();
  if (have) {
    j = s_jobs.front();
    s_jobs.pop_front();
  }
  xSemaphoreGive(s_lock);
  return have;
}

// PCM of a whole WAV in b: offset and bytes. A streamed WAV carries 0xFFFFFFFF
// sizes, so its data chunk runs to the end.
bool wavData(const uint8_t* b, size_t n, bool capped, size_t& off, size_t& bytes, uint32_t& rate, String& err) {
  err = "not 16-bit mono PCM WAV";
  if (n < 12 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) return false;
  bool fmtOk = false;
  for (size_t i = 12; i + 8 <= n;) {
    uint32_t sz;
    memcpy(&sz, b + i + 4, 4);
    if (!memcmp(b + i, "data", 4)) {
      off = i + 8;
      if (sz != 0xFFFFFFFF && sz > n - off && !capped) {
        err = "TTS audio was cut short";
        return false;
      }
      bytes = (sz == 0xFFFFFFFF || sz > n - off) ? n - off : sz;
      bytes &= ~(size_t)1;
      return fmtOk && bytes;
    }
    if ((uint64_t)i + 8 + sz > n) return false;
    if (!memcmp(b + i, "fmt ", 4) && sz >= 16) {
      uint16_t fmt, ch, bits;
      memcpy(&fmt, b + i + 8, 2);
      memcpy(&ch, b + i + 10, 2);
      memcpy(&rate, b + i + 12, 4);
      memcpy(&bits, b + i + 22, 2);
      fmtOk = fmt == 1 && ch == 1 && bits == 16 && rate >= 8000 && rate <= 48000;
    }
    i += 8 + sz + (sz & 1);
  }
  return false;
}

bool sameSettings(const Job& j, String& err) {
  if (deck::haCredGeneration() == j.credGen) return true;
  err = "the Home Assistant settings changed";
  return false;
}

// Asks Home Assistant for the line as WAV and reads all of it into PSRAM.
bool fetch(const Job& j, uint8_t*& buf, size_t& len, String& err) {
  buf = nullptr;
  len = 0;
  deck::HaTtsVoice v;
  if (!sameSettings(j, err) || !deck::haTtsVoice(v, err, 5000) || !sameSettings(j, err)) return false;
  String path;
  {
    HTTPClient http;
    if (!deck::haOpenRest(http, "/api/tts_get_url", err) || !sameSettings(j, err)) return false;
    http.addHeader("Content-Type", "application/json");
    JsonDocument req(psramJson());
    req["engine_id"] = v.engine;
    req["message"] = j.text;
    if (v.language.length()) req["language"] = v.language;
    JsonObject o = req["options"].to<JsonObject>();
    if (v.voice.length()) o["voice"] = v.voice;
    o["preferred_format"] = "wav";
    o["preferred_sample_rate"] = RATE;
    o["preferred_sample_channels"] = 1;
    o["preferred_sample_bytes"] = 2;
    String body;
    serializeJson(req, body);
    const int code = http.POST(body);
    if (code == 200) {
      JsonDocument r(psramJson());
      // "path", not "url": the url may carry Home Assistant's external address.
      if (!deserializeJson(r, http.getString())) path = (const char*)(r["path"] | "");
    }
    http.end();
    if (!path.length()) {
      err = "TTS URL failed, HTTP " + String(code);
      return false;
    }
  }
  if (!sameSettings(j, err)) return false;
  HTTPClient http;
  if (!deck::haOpenRest(http, path.c_str(), err) || !sameSettings(j, err)) return false;
  http.setTimeout(10000);
  const int code = http.GET();
  auto* in = code == 200 ? http.getStreamPtr() : nullptr;
  if (!in) {
    http.end();
    err = "TTS audio failed, HTTP " + String(code);
    return false;
  }
  const int size = http.getSize();  // -1 when streamed
  size_t cap = 0;
  bool ok = true;
  const size_t want = size >= 0 ? min((size_t)size, MAX_BYTES) : MAX_BYTES;
  bool stalled = false;
  for (uint32_t last = millis(); len < want;) {
    const int avail = in->available();
    if (avail <= 0) {
      if (!http.connected()) break;
      stalled = millis() - last > IDLE_MS;
      if (stalled) break;
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    if (len == cap) {
      // A known size in one go; else doubling, so a long line is copied only a few times.
      size_t next = size > 0 && !cap ? (size_t)size : max(cap * 2, FIRST_ALLOC);
      next = min(next, MAX_BYTES);
      uint8_t* grown = (uint8_t*)heap_caps_realloc(buf, next, MALLOC_CAP_SPIRAM);
      if (!grown) {
        err = "out of memory";
        ok = false;
        break;
      }
      buf = grown;
      cap = next;
    }
    const int got = in->read(buf + len, min<size_t>({(size_t)avail, cap - len, READ_CHUNK}));
    if (got > 0) {
      len += got;
      last = millis();
    } else if (millis() - last > IDLE_MS) {
      stalled = true;
      break;
    }
    vTaskDelay(1);  // the idle task and lower work on core 0 get a turn
  }
  http.end();
  // HTTP/1.0: Home Assistant closes the socket at the end, so silence means a stall.
  if (ok && (stalled || (size > 0 && len < want))) {
    err = "TTS audio was cut short";
    ok = false;
  }
  if (ok && !len) {
    err = "TTS audio was empty";
    ok = false;
  }
  if (!ok) {
    heap_caps_free(buf);
    buf = nullptr;
  }
  return ok;
}

void speak(const Job& j) {
  const uint32_t t0 = millis();
  uint8_t* buf;
  size_t len;
  String err;
  if (!fetch(j, buf, len, err)) {
    setError(err);
    return;
  }
  s_fetchMs = millis() - t0;
  s_bytes = len;
  size_t off, bytes;
  uint32_t rate;
  if (!wavData(buf, len, len >= MAX_BYTES, off, bytes, rate, err)) {
    heap_caps_free(buf);
    setError(err);
    return;
  }
  if (off & 1) {  // samples must be 16-bit aligned
    memmove(buf, buf + off, bytes);
    off = 0;
  }
  int16_t* pcm = (int16_t*)(buf + off);
  // Waits for the notification's sound or the line before it; night or a speaker
  // switched off meanwhile drops it.
  for (const uint32_t w0 = millis();;) {
    err = "";
    if (!audioNotifyAllowed()) err = "dropped: night or the speaker is off";
    else if (sameSettings(j, err)) {
      const AudioPlay r = audioPlayPcmIfIdle(buf, pcm, bytes / 2, rate, j.vol);
      if (r == AUDIO_PLAY_STARTED) break;
      if (r == AUDIO_PLAY_FAILED) err = "the audio task did not take it";
      else if (millis() - w0 > QUEUE_WAIT_MS) err = "the speaker stayed busy";
    }
    if (err.length()) {
      heap_caps_free(buf);
      setError(err);
      return;
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  s_spoken = s_spoken + 1;
  setError("");
}

void task(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    Job j;
    while (takeJob(j)) speak(j);
  }
}

}  // namespace

bool audioSay(const String& text, uint8_t vol, String& err) {
  if (!s_lock) s_lock = xSemaphoreCreateMutex();
  if (!s_lock) {
    err = "out of memory";
    return false;
  }
  // PSRAM stack: the worker never touches flash (NVS, LittleFS).
  if (!s_task && xTaskCreatePinnedToCoreWithCaps(task, "audio_say", 6144, nullptr, 2, &s_task, 0, MALLOC_CAP_SPIRAM) != pdPASS) {
    s_task = nullptr;
    err = "the speech task did not start";
    setError(err);
    return false;
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  const bool room = s_jobs.size() < QUEUE_MAX;
  if (room) s_jobs.push_back({text, vol, deck::haCredGeneration()});
  xSemaphoreGive(s_lock);
  if (room) {
    xTaskNotifyGive(s_task);
  } else {
    err = "the speech queue is full";
    setError(err);
  }
  return room;
}

void audioSayStatusJson(JsonObject o) {
  o["say_spoken"] = s_spoken;
  o["say_fetch_ms"] = s_fetchMs;
  o["say_bytes"] = s_bytes;
  o["say_stack_free"] = s_task ? uxTaskGetStackHighWaterMark(s_task) : 0;
  if (!s_lock) return;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  o["say_error"] = s_lastErr;
  xSemaphoreGive(s_lock);
}
