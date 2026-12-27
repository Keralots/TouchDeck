// ESP32-P4: IDF's last restart step resets the CPUs only, with the display and
// SDIO DMA still running, and now and then died of a store access fault in the
// ROM cache write-back. Reset the whole chip instead.
#include <sdkconfig.h>

#if CONFIG_IDF_TARGET_ESP32P4
#include <esp_attr.h>
#include <esp_cpu.h>
#include <esp_rom_sys.h>

// Also the end of a panic. Needs -Wl,--wrap=esp_restart_noos.
extern "C" void IRAM_ATTR __wrap_esp_restart_noos(void) {
  // A panic stalls the other core, and the stall outlives this reset.
  esp_cpu_unstall(0);
  esp_cpu_unstall(1);
  esp_rom_software_reset_system();
  for (;;) {}
}
#endif
