// ESP-Hosted starts its SDIO and RPC tasks (priority 23) with no core affinity,
// so under network load they preempt the deck loop on core 1. This pins them
// to core 0, next to lwIP. Linked with -Wl,--wrap=xTaskCreatePinnedToCore.
// Also decides where ESP-Hosted's DMA buffers live.
#include "board.h"

#if defined(BOARD_WIFI_ESP_HOSTED)
#if !defined(HOSTED_TASK_WRAP)
#error "ESP-Hosted boards need -Wl,--wrap=xTaskCreatePinnedToCore and -D HOSTED_TASK_WRAP=1 (platformio.ini)"
#endif
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_heap_caps.h>
#include <string.h>
#include "hosted_core.h"
extern "C" {
#include <esp_hosted_os_abstraction.h>
}

// ESP-Hosted reads what the C6 has queued into one block (28 KB seen) and
// asserts when internal DMA memory has none that big. Those buffers go to
// PSRAM, single packets only when internal memory is out. 128 = L2 cache line,
// which the SDMMC driver demands of PSRAM buffers.
static void* hostedAlloc(size_t size, size_t align) {
  constexpr uint32_t CAPS = MALLOC_CAP_DMA | MALLOC_CAP_8BIT;
  constexpr size_t PACKET_MAX = 2048, LINE = 128;
  void* p = size <= PACKET_MAX ? heap_caps_aligned_alloc(align, size, CAPS | MALLOC_CAP_INTERNAL) : nullptr;
  if (!p) p = heap_caps_aligned_alloc(LINE, (size + LINE - 1) & ~(LINE - 1), CAPS | MALLOC_CAP_SPIRAM);
  return p ? p : heap_caps_aligned_alloc(align, size, CAPS | MALLOC_CAP_INTERNAL);
}

void hostedMemoryBegin() { g_hosted_osi_funcs._h_malloc_align = hostedAlloc; }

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
