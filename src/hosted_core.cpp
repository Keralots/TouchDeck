// ESP-Hosted starts its SDIO and RPC tasks (priority 23) with no core affinity,
// so under network load they preempt the deck loop on core 1. This pins them
// to core 0, next to lwIP. Linked with -Wl,--wrap=xTaskCreatePinnedToCore.
#include "board.h"

#if defined(BOARD_WIFI_ESP_HOSTED)
#if !defined(HOSTED_TASK_WRAP)
#error "ESP-Hosted boards need -Wl,--wrap=xTaskCreatePinnedToCore and -D HOSTED_TASK_WRAP=1 (platformio.ini)"
#endif
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <string.h>

extern "C" BaseType_t __real_xTaskCreatePinnedToCore(TaskFunction_t fn, const char* const name, const uint32_t stack,
                                                      void* const arg, UBaseType_t prio, TaskHandle_t* const out,
                                                      const BaseType_t core);

extern "C" BaseType_t __wrap_xTaskCreatePinnedToCore(TaskFunction_t fn, const char* const name, const uint32_t stack,
                                                     void* const arg, UBaseType_t prio, TaskHandle_t* const out,
                                                     const BaseType_t core) {
  const bool hosted = name && (!strncmp(name, "sdio_", 5) || !strncmp(name, "rpc_", 4));
  return __real_xTaskCreatePinnedToCore(fn, name, stack, arg, prio, out,
                                        hosted && core == tskNO_AFFINITY ? 0 : core);
}
#endif
