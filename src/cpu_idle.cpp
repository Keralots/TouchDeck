// Bench hook: CPU busy % per core, from the idle tasks' run-time counters (as device metrics).
#include <Arduino.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/idf_additions.h>

// Busy % of each core since the previous call; the first call starts counting.
void cpuBusy(float out[2]) {
  static uint32_t wall0 = 0, idle0[2] = {};
  const uint32_t wall = (uint32_t)esp_timer_get_time();
  for (int c = 0; c < 2; c++) {
    const uint32_t idle = ulTaskGetIdleRunTimeCounterForCore(c);
    out[c] = wall0 && wall != wall0 ? constrain(100.0f * (1.0f - (float)(idle - idle0[c]) / (wall - wall0)), 0.0f, 100.0f) : 0;
    idle0[c] = idle;
  }
  wall0 = wall;
}
