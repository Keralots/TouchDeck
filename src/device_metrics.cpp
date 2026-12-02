#include "device_metrics.h"
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "lang/lang.h"

namespace {

PcSource* s_src = nullptr;
uint32_t s_version = 0;

// Heap counters only: a PSRAM heap walk drops DSI frames on the P4.
float usedPct(uint32_t caps) {
  const size_t total = heap_caps_get_total_size(caps);
  return total ? 100.0f * (1.0f - (float)heap_caps_get_free_size(caps) / total) : NAN;
}

void put(uint8_t id, const char* name, const char* unit, float value) {
  PcMetricData& d = s_src->data;
  PcMetric& m = d.metrics[d.count++];
  m.id = id;
  strlcpy(m.name, name, sizeof(m.name));
  strlcpy(m.unit, unit, sizeof(m.unit));
  m.value = value;
  SlotHistory& h = s_src->hist[id];
  h.metricId = id;
  h.samples[h.head] = value;
  h.head = (uint8_t)((h.head + 1) % PC_HISTORY_LEN);
  if (h.count < PC_HISTORY_LEN) h.count++;
}

}  // namespace

void deviceMetricsTick() {
  static uint32_t last = 0, wall0 = 0, idle0[2] = {};
  static uint32_t rssiAt = 0;
  static int rssi = 0;
  const uint32_t now = millis();
  if (s_src && now - last < 1000) return;
  if (!s_src) {
    s_src = (PcSource*)heap_caps_calloc(1, sizeof(PcSource), MALLOC_CAP_SPIRAM);
    if (!s_src) s_src = (PcSource*)calloc(1, sizeof(PcSource));
    if (!s_src) return;
    strlcpy(s_src->id, DEVICE_PC_ID, sizeof(s_src->id));
    strlcpy(s_src->name, "TouchDeck", sizeof(s_src->name));
    s_src->used = true;
  }
  last = now;

  // Run-time stats count in esp_timer microseconds (32-bit, wraps safely in a delta).
  const uint32_t wall = (uint32_t)esp_timer_get_time();
  float busy[2];
  for (int c = 0; c < 2; c++) {
    const uint32_t idle = ulTaskGetIdleRunTimeCounterForCore(c);
    busy[c] = wall0 ? constrain(100.0f * (1.0f - (float)(idle - idle0[c]) / (wall - wall0)), 0.0f, 100.0f) : NAN;
    idle0[c] = idle;
  }
  wall0 = wall;
  // Over ESP-Hosted (P4) the RSSI is a call to the WiFi chip, so not every second.
  if (!rssiAt || now - rssiAt >= 10000) {
    rssiAt = now | 1;
    rssi = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0;
  }

  s_src->data.count = 0;
  put(DEV_CPU, "CPU", "%", (busy[0] + busy[1]) / 2);
  put(DEV_CPU0, "CPU 0", "%", busy[0]);
  put(DEV_CPU1, "CPU 1", "%", busy[1]);
  put(DEV_RAM, "RAM", "%", usedPct(MALLOC_CAP_INTERNAL));
  put(DEV_PSRAM, "PSRAM", "%", usedPct(MALLOC_CAP_SPIRAM));
  put(DEV_UPTIME, tx(L_UPTIME), "s", (float)(esp_timer_get_time() / 1000000));
  put(DEV_WIFI, "WiFi", "dBm", rssi ? (float)rssi : NAN);
  s_src->data.online = true;
  s_src->data.lastReceived = s_src->data.sampleMs = now;
  s_version++;
}

uint32_t deviceMetricsVersion() { return s_version; }

const PcSource* deviceSource() { return s_src; }
