// Bench hook: CPU busy % per core, from the time the idle task spends in its hook loop.
#include <Arduino.h>
#include "esp_freertos_hooks.h"
#include "esp_cpu.h"

namespace {
volatile uint32_t s_last[2], s_idle[2];

// Returning false keeps the idle task looping here, so gaps between calls are other work.
template <int C>
bool idleHook() {
  const uint32_t now = esp_cpu_get_cycle_count(), d = now - s_last[C];
  s_last[C] = now;
  if (d < 4000) s_idle[C] += d;
  return false;
}
}  // namespace

// Busy % of each core since the previous call; the first call starts counting.
void cpuBusy(float out[2]) {
  static bool on = false;
  static uint32_t t0, idle0[2];
  if (!on) {
    esp_register_freertos_idle_hook_for_cpu(idleHook<0>, 0);
    esp_register_freertos_idle_hook_for_cpu(idleHook<1>, 1);
    on = true;
  }
  const uint32_t now = micros(), us = now - t0;
  const float cyc = (float)us * getCpuFrequencyMhz();
  for (int c = 0; c < 2; c++) {
    const uint32_t i = s_idle[c];
    out[c] = us && t0 ? 100.0f * (1 - (i - idle0[c]) / cyc) : 0;
    idle0[c] = i;
  }
  t0 = now;
}
