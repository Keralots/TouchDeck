// RGB panel (ESP32-S31): the LCD peripheral scans one of three PSRAM
// framebuffers. A frame is built into a free one and swapped in at a frame end,
// so nothing tears. No bounce buffers: their interrupt waits during flash writes.
#include "board.h"
#if defined(BOARD_DISPLAY_RGB)
#include "deck_panel_int.h"
#include <algorithm>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>
#include <esp_timer.h>

namespace deck {
namespace {

constexpr int NFB = 3;
constexpr int64_t PERIOD_US = (int64_t)(NATIVE_W + BOARD_RGB_HSYNC + BOARD_RGB_HBP + BOARD_RGB_HFP) *
                              (NATIVE_H + BOARD_RGB_VSYNC + BOARD_RGB_VBP + BOARD_RGB_VFP) / BOARD_RGB_PCLK_MHZ;

esp_lcd_panel_handle_t s_panel = nullptr;
uint16_t* s_fb[NFB] = {};
DirtyMask s_stale[NFB];  // what each framebuffer lacks of the latest LVGL frame
int s_glass = 0;         // being scanned
int s_pending = -1;      // presented, scanned from the next frame end on
SemaphoreHandle_t s_swapped = nullptr;
volatile bool s_swapPending = false;
portMUX_TYPE s_syncMux = portMUX_INITIALIZER_UNLOCKED;
int64_t s_frameEndUs = 0;  // s_syncMux
int64_t s_shownUs = 0;
uint32_t s_buildUs = 15000;  // composed frame build time, smoothed

// The scan has read a whole framebuffer; the next one starts from the framebuffer drawn last.
bool IRAM_ATTR onFrameEnd(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t*, void*) {
  const int64_t now = esp_timer_get_time();
  portENTER_CRITICAL_ISR(&s_syncMux);
  s_frameEndUs = now;
  portEXIT_CRITICAL_ISR(&s_syncMux);
  if (!s_swapPending) return false;
  s_swapPending = false;
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(s_swapped, &woken);
  return woken == pdTRUE;
}

int64_t lastFrameEndUs() {
  portENTER_CRITICAL(&s_syncMux);
  const int64_t v = s_frameEndUs;
  portEXIT_CRITICAL(&s_syncMux);
  return v;
}

int64_t frameEndAfter(int64_t t) {
  const int64_t v = lastFrameEndUs();
  return t <= v ? v : v + (t - v + PERIOD_US - 1) / PERIOD_US * PERIOD_US;
}

void settle() {
  if (s_pending < 0) return;
  if (xSemaphoreTake(s_swapped, pdMS_TO_TICKS(60)) != pdTRUE) {
    s_swapPending = false;
    countMissedSync();
  }
  s_glass = s_pending;
  s_pending = -1;
}

int freeFb() {
  int best = -1;
  for (int k = 0; k < NFB; k++) {
    if (k == s_glass || k == s_pending) continue;
    if (best < 0 || (s_stale[best].full && !s_stale[k].full)) best = k;
  }
  return best;
}

void presentFrame(const Frame& f, bool backToBack) {
  const int64_t f0 = esp_timer_get_time();
  frameStarted(f, f0, backToBack);
  const bool plain = !f.comp;
  if (plain)
    for (DirtyMask& m : s_stale) m.add(f.dirty);
  const int x = freeFb();
  uint16_t* dst = s_fb[x];
  DirtyMask dirty = s_stale[x];
  dirty.add(f.effectDirty);
  if (!plain || !frameBuildDirty(f, dst, dirty)) frameBuild(f, dst, 0);
  const bool complete = frameReleaseOverlays(f);
  s_stale[x].clear();
  if (plain && complete) s_stale[x].add(f.effectDirty);  // overlays sit on these cells
  else s_stale[x].full = true;
  const int64_t built = esp_timer_get_time();
  if (!plain) s_buildUs = (s_buildUs * 3 + (uint32_t)(built - f0)) / 4;
  if (f.releaseLv) frameReleaseLv();
  settle();
  while (f.showAtUs && frameEndAfter(esp_timer_get_time()) + PERIOD_US / 2 < f.showAtUs) delay(1);
  // One of the driver's own framebuffers: written back from the cache, then selected.
  esp_lcd_panel_draw_bitmap(s_panel, 0, 0, NATIVE_W, NATIVE_H, dst);
  s_swapPending = true;
  s_pending = x;
  const int64_t end = esp_timer_get_time();
  s_shownUs = frameEndAfter(end);
  frameFinished(f, f0, (uint32_t)(built - f0), (uint32_t)(end - built), (uint32_t)(end - f0));
}

bool fail(const char* step, esp_err_t e) {
  Serial.printf("Deck panel: RGB %s failed: %s\n", step, esp_err_to_name(e));
  return false;
}

}  // namespace

int64_t transportLastSyncUs() { return 0; }

int64_t transportPresentUs(int64_t nowUs) {
  if (!lastFrameEndUs()) return 0;
  return std::max(frameEndAfter(nowUs + s_buildUs), s_shownUs + PERIOD_US);
}

int64_t transportOverlayPresentUs(int64_t nowUs) {
  if (!lastFrameEndUs()) return 0;
  return std::max(frameEndAfter(nowUs + 2000), s_shownUs + PERIOD_US);
}

bool transportBackToBack() { return true; }

bool panelScanRingOption() { return false; }

int64_t transportAnimTargetUs(int64_t nowUs, int64_t* periodUs) {
  if (!lastFrameEndUs()) return 0;
  *periodUs = PERIOD_US;
  return frameEndAfter(nowUs + 20000);
}

bool transportBegin() {
  constexpr int DATA[] = {BOARD_RGB_DATA_PINS};
  esp_lcd_rgb_panel_config_t pc = {};
  pc.clk_src = LCD_CLK_SRC_DEFAULT;
  pc.dma_burst_size = 128;
  pc.data_width = 24;
  pc.in_color_format = LCD_COLOR_FMT_RGB565;  // converted by the peripheral; the vendor feeds RGB888
  pc.out_color_format = LCD_COLOR_FMT_RGB888;
  pc.de_gpio_num = (gpio_num_t)BOARD_RGB_PIN_DE;
  pc.pclk_gpio_num = (gpio_num_t)BOARD_RGB_PIN_PCLK;
  pc.vsync_gpio_num = (gpio_num_t)BOARD_RGB_PIN_VSYNC;
  pc.hsync_gpio_num = (gpio_num_t)BOARD_RGB_PIN_HSYNC;
  pc.disp_gpio_num = GPIO_NUM_NC;
  for (int i = 0; i < 24; i++) pc.data_gpio_nums[i] = (gpio_num_t)DATA[i];
  pc.timings.pclk_hz = BOARD_RGB_PCLK_MHZ * 1000000;
  pc.timings.h_res = NATIVE_W;
  pc.timings.v_res = NATIVE_H;
  pc.timings.hsync_pulse_width = BOARD_RGB_HSYNC;
  pc.timings.hsync_back_porch = BOARD_RGB_HBP;
  pc.timings.hsync_front_porch = BOARD_RGB_HFP;
  pc.timings.vsync_pulse_width = BOARD_RGB_VSYNC;
  pc.timings.vsync_back_porch = BOARD_RGB_VBP;
  pc.timings.vsync_front_porch = BOARD_RGB_VFP;
  pc.timings.flags.pclk_active_neg = true;
  pc.num_fbs = NFB;
  pc.bounce_buffer_size_px = NATIVE_W * BOARD_RGB_BOUNCE_LINES;
  pc.flags.fb_in_psram = true;
  esp_err_t e = esp_lcd_new_rgb_panel(&pc, &s_panel);
  if (e != ESP_OK) return fail("panel", e);
  s_swapped = xSemaphoreCreateBinary();
  esp_lcd_rgb_panel_event_callbacks_t cbs = {};
  cbs.on_frame_buf_complete = onFrameEnd;
  if ((e = esp_lcd_rgb_panel_register_event_callbacks(s_panel, &cbs, nullptr)) != ESP_OK) return fail("callbacks", e);
  if ((e = esp_lcd_panel_reset(s_panel)) != ESP_OK) return fail("reset", e);
  if ((e = esp_lcd_panel_init(s_panel)) != ESP_OK) return fail("start", e);
  void* fb[NFB] = {};
  if ((e = esp_lcd_rgb_panel_get_frame_buffer(s_panel, NFB, &fb[0], &fb[1], &fb[2])) != ESP_OK)
    return fail("framebuffers", e);
  for (int k = 0; k < NFB; k++) {
    s_fb[k] = (uint16_t*)fb[k];
    s_stale[k].clear();
    s_stale[k].full = true;
  }
  return true;
}

void transportTask(void*) {
  Frame cur = {};
  bool backToBack = false;
  for (;;) {
    if (quiesceRequested()) quiesceAck();
    if (!frameDecide(cur)) {
      settle();
      frameIdleWait();
      backToBack = false;
      continue;
    }
    presentFrame(cur, backToBack);
    backToBack = true;
  }
}

}  // namespace deck

#endif  // BOARD_DISPLAY_RGB
