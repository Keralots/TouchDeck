// MIPI-DSI video-mode panel (ESP32-P4): the DPI driver scans one of three
// PSRAM framebuffers continuously. A frame is built into a free one and
// swapped in at the end of a refresh (no tearing, no TE); the next frame is
// built while that swap is still pending. PSRAM moves a whole frame in ~17 ms,
// so plain LVGL frames copy only what changed since the buffer was last used.
// Panel init commands, timing and pins come from the board header.
#include "board.h"
#if defined(BOARD_DISPLAY_MIPI_DSI)
#include "deck_panel_int.h"
#include "settings.h"
#include "debug_anim.h"
#include <esp_lcd_mipi_dsi.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_ldo_regulator.h>
#include <esp_timer.h>
#include <esp32p4/rom/cache.h>
#include <esp_lcd_panel_interface.h>
#include <esp_private/dw_gdma.h>
#include <hal/dw_gdma_ll.h>
#include <hal/lcd_types.h>
#include <soc/cache_reg.h>
#include <soc/soc.h>

namespace deck {
namespace {

struct InitCmd {
  uint8_t cmd;
  uint8_t data[14];
  uint8_t len;
  uint16_t delayMs;
};
constexpr InitCmd INIT_CMDS[] = {BOARD_DSI_INIT_CMDS};

#ifndef BOARD_LCD_RST_WAIT_MS
#define BOARD_LCD_RST_WAIT_MS 20
#endif
#ifndef BOARD_LCD_RST_AFTER_BUS
#define BOARD_LCD_RST_AFTER_BUS 0
#endif

constexpr int NFB = 3;
constexpr int64_t PERIOD_US = (int64_t)(NATIVE_W + BOARD_DPI_HSYNC + BOARD_DPI_HBP + BOARD_DPI_HFP) *
                              (NATIVE_H + BOARD_DPI_VSYNC + BOARD_DPI_VBP + BOARD_DPI_VFP) / BOARD_DPI_CLK_MHZ;
// No swap is asked for this close before a refresh ends: the scan DMA has
// started on its next framebuffer by the time refresh_done fires.
constexpr int64_t SWAP_GUARD_US = 1500;
// Loop render of an animation frame plus its dirty copy: p95 19 ms on the 7B.
constexpr int64_t ANIM_LEAD_US = 20000;

esp_lcd_panel_handle_t s_dpi = nullptr;
uint16_t* s_fb[NFB] = {};
DirtyMask s_stale[NFB];  // what each framebuffer lacks of the latest LVGL frame
DirtyMask s_effects[NFB];  // cells overlays and dots painted over the base on each framebuffer
// What the overlays and dots on each framebuffer look like; valid = they may be kept as they are.
OverlayRun s_fbOverlays[NFB][PANEL_OVERLAY_SLOTS];
uint32_t s_fbDots[NFB];
bool s_fbFxValid[NFB];
Frame s_bare;  // flush task only: f without overlays and dots

uint32_t dotsKey(const Frame& f) {
  return f.dotAlpha ? (uint32_t)f.dotAlpha << 24 | f.dotCount << 16 | f.dotActive << 8 | f.dotsV : 0;
}

bool intersects(const DirtyMask& a, const DirtyMask& b) {
  if (a.full || b.full) return true;
  for (int r = 0; r < DIRTY_ROWS; r++)
    if (a.rows[r] & b.rows[r]) return true;
  return false;
}
int s_glass = 0;         // being scanned
int s_pending = -1;      // presented, scanned from the next refresh on
SemaphoreHandle_t s_swapped = nullptr;
volatile bool s_swapPending = false;
volatile int s_swapFb = -1;  // the swap is done once the scan reads it; -1 = any refresh
portMUX_TYPE s_syncMux = portMUX_INITIALIZER_UNLOCKED;
int64_t s_vsyncUs = 0;   // last refresh end (s_syncMux)
int64_t s_shownUs = 0;   // refresh that shows the last presented frame
uint32_t s_buildUs = 15000;  // composed frame build time, smoothed

// Scan ring: the stock driver restarts the scan DMA from an ISR after every
// frame, and a flash write holds that ISR off (green screen, arduino-esp32
// #13026). These link list items loop on their own instead; the hardware
// clears an item's valid bit as it goes, refresh_done sets them again.
constexpr int RING = 120;  // ~2 s of scanning with no ISR
dw_gdma_channel_handle_t s_dma = nullptr;
dw_gdma_link_list_handle_t s_ring = nullptr;
dw_gdma_link_list_item_t* s_lli[RING];  // uncached views
uint32_t s_ringBase = 0;                // item 0 as the DMA addresses it
volatile bool s_ringOn = false;

// esp_lcd_dpi_panel_t from IDF 5.5.4 esp_lcd_panel_dpi.c, up to the DMA
// link lists; ringBegin checks it against the public getters before use.
struct DpiPeek {
  esp_lcd_panel_t base;
  esp_lcd_dsi_bus_handle_t bus;
  uint8_t virtualChannel;
  uint8_t curFb;
  uint8_t numFbs;
  uint8_t* fbs[3];
  uint32_t hPixels;
  uint32_t vPixels;
  size_t fbSize;
  size_t bitsPerPixel;
  lcd_color_format_t inFormat;
  lcd_color_format_t outFormat;
  dw_gdma_channel_handle_t dmaChan;
  intr_handle_t brgIntr;
  dw_gdma_link_list_handle_t linkLists[3];
};

// The framebuffer the scan DMA reads now, from its source address; -1 = unknown.
int s_scanCh = -1;
int IRAM_ATTR scanFb() {
  if (s_scanCh < 0) return -1;
  const uint32_t a = DW_GDMA.ch[s_scanCh].sar0.val;
  for (int k = 0; k < NFB; k++) {
    const uint32_t b = (uint32_t)s_fb[k];
    if (a >= b && a < b + (uint32_t)NATIVE_W * NATIVE_H * 2) return k;
  }
  return -1;
}

// The item the DMA fetches next.
inline int ringNext() {
  int ch = 0;
  dw_gdma_channel_get_id(s_dma, &ch);
  const uint32_t at = (uint32_t)dw_gdma_ll_channel_get_current_link_list_item_addr(&DW_GDMA, ch);
  return (int)((at - s_ringBase) / sizeof(dw_gdma_link_list_item_t) % RING);
}

// Takes the channel over at a frame end, then never fires again.
bool IRAM_ATTR onScanEnd(dw_gdma_channel_handle_t chan, const dw_gdma_trans_done_event_data_t*, void*) {
  dw_gdma_channel_use_link_list(chan, s_ring);
  dw_gdma_channel_enable_ctrl(chan, true);
  s_ringOn = true;
  return false;
}

void IRAM_ATTR ringArm() {
  for (dw_gdma_link_list_item_t* l : s_lli) l->ctrl_hi.shadowreg_or_lli_valid = 1;
}

// The ring ran dry (ISRs held off longer than RING frames): resume it.
bool IRAM_ATTR onRingDry(dw_gdma_channel_handle_t chan, const dw_gdma_break_event_data_t*, void*) {
  ringArm();
  dw_gdma_channel_continue(chan);
  return false;
}

// Points every item at fb, the next one to be fetched first.
void ringShow(const void* fb) {
  const int n = ringNext();
  for (int k = 0; k < RING; k++) s_lli[(n + k) % RING]->sar_lo.sar0 = (uint32_t)fb;
}

bool ringBegin(void* const fb[NFB]) {
  auto* p = (DpiPeek*)s_dpi;
  bool ok = p->numFbs == NFB && p->hPixels == NATIVE_W && p->vPixels == NATIVE_H &&
            p->fbSize == (size_t)NATIVE_W * NATIVE_H * 2 && p->bitsPerPixel == 16 && p->dmaChan;
  for (int k = 0; ok && k < NFB; k++) ok = p->fbs[k] == fb[k] && p->linkLists[k];
  dw_gdma_link_list_item_t* tmpl = ok ? dw_gdma_link_list_get_item(p->linkLists[0], 0) : nullptr;
  if (!tmpl || tmpl->sar_lo.sar0 != (uint32_t)fb[0]) {
    Serial.println("Deck panel: unknown DPI driver layout, scan ring off");
    return false;
  }
  dw_gdma_channel_get_id(p->dmaChan, &s_scanCh);
  dw_gdma_link_list_config_t lc = {};
  lc.num_items = RING;
  lc.link_type = DW_GDMA_LINKED_LIST_TYPE_CIRCULAR;
  if (dw_gdma_new_link_list(&lc, &s_ring) != ESP_OK) return false;
  for (int k = 0; k < RING; k++) s_lli[k] = dw_gdma_link_list_get_item(s_ring, k);
  s_ringBase = (uint32_t)s_lli[RING - 1]->llp_lo.loc0 << 6;
  for (int k = 0; k < RING; k++) {
    memcpy((void*)s_lli[k], (const void*)tmpl, sizeof(dw_gdma_link_list_item_t));
    dw_gdma_lli_set_next(s_lli[k], s_lli[(k + 1) % RING]);
    dw_gdma_block_markers_t m = {};
    m.is_valid = true;
    dw_gdma_lli_set_block_markers(s_lli[k], m);
  }
  s_dma = p->dmaChan;
  // Same user data as the driver's own callback, in case one more of those runs.
  dw_gdma_event_callbacks_t cbs = {};
  cbs.on_full_trans_done = onScanEnd;
  cbs.on_invalid_block = onRingDry;
  if (dw_gdma_channel_register_event_callbacks(s_dma, &cbs, p) != ESP_OK) return false;
  for (int i = 0; i < 10 && !s_ringOn; i++) delay(10);
  Serial.printf("Deck panel: scan ring %s\n", s_ringOn ? "on" : "NOT started");
  return s_ringOn;
}

// The DPI DMA picks the last presented framebuffer when it restarts at the
// end of a refresh, so the first refresh_done after a swap frees the old one.
bool IRAM_ATTR onRefreshDone(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*, void*) {
  const int64_t now = esp_timer_get_time();
  if (s_ringOn) ringArm();
  portENTER_CRITICAL_ISR(&s_syncMux);
  s_vsyncUs = now;
  portEXIT_CRITICAL_ISR(&s_syncMux);
  if (!s_swapPending) return false;
  // The ring's next item is already fetched when a swap rewrites it, so the
  // swap lands one refresh later: wait until the scan reads the new framebuffer.
  if (s_ringOn && s_swapFb >= 0 && scanFb() != s_swapFb) return false;
  s_swapPending = false;
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(s_swapped, &woken);
  return woken == pdTRUE;
}

int64_t lastVsyncUs() {
  portENTER_CRITICAL(&s_syncMux);
  const int64_t v = s_vsyncUs;
  portEXIT_CRITICAL(&s_syncMux);
  return v;
}

// The first refresh end after t.
int64_t vsyncAfter(int64_t t) {
  const int64_t v = lastVsyncUs();
  return t <= v ? v : v + (t - v + PERIOD_US - 1) / PERIOD_US * PERIOD_US;
}

void waitRefresh() {
  s_swapFb = -1;
  s_swapPending = true;
  if (xSemaphoreTake(s_swapped, pdMS_TO_TICKS(50)) != pdTRUE) {
    s_swapPending = false;
    countMissedSync();
  }
}

// The presented framebuffer is on the glass: the one before it is free.
void settle() {
  if (s_pending < 0) return;
  if (xSemaphoreTake(s_swapped, pdMS_TO_TICKS(50)) != pdTRUE) {
    s_swapPending = false;
    countMissedSync();
  }
  s_glass = s_pending;
  s_pending = -1;
}

// L2 cache prefetch over the PSRAM window: sequential reads get ~1.75x faster
// (9.4 -> 5.3 ms per frame). ROM calls, IDF has no API for it.
void prefetchBegin() {
  struct l1_dcache_l2_autoload_config ac = {};
  ac.order = CACHE_AUTOLOAD_POSITIVE;
  ac.trigger = CACHE_AUTOLOAD_MISS_TRIGGER;
  ac.ena0 = 1;
  ac.addr0 = SOC_EXTRAM_LOW;
  ac.size0 = SOC_EXTRAM_HIGH - SOC_EXTRAM_LOW;
  Cache_Config_L2_Cache_Autoload(&ac);
  Cache_Enable_L2_Cache_Autoload();
}

// Every flash write resumes the cache with its boot setting: prefetch off.
inline void prefetchKeep() {
  if (!REG_GET_BIT(CACHE_L2_CACHE_AUTOLOAD_CTRL_REG, CACHE_L2_CACHE_AUTOLOAD_ENA)) Cache_Enable_L2_Cache_Autoload();
}

// A framebuffer to build into; for a plain frame the one that needs least.
int pickBack(bool plain) {
  for (;;) {
    int best = -1;
    for (int k = 0; k < NFB; k++) {
      if (k == s_glass || k == s_pending) continue;
      if (best < 0 || (s_stale[best].full && !s_stale[k].full)) best = k;
    }
    if (!plain || !s_stale[best].full || s_pending < 0) return best;
    settle();  // the one leaving the glass may need less than a whole copy
  }
}

// Build f into a free framebuffer and present it. Returns with the swap
// pending: the next build runs while this frame waits for its refresh.
void presentFrame(const Frame& f, bool backToBack) {
  const int64_t f0 = esp_timer_get_time();
  frameStarted(f, f0, backToBack);
  prefetchKeep();
  const bool plain = !f.comp;
  if (plain)
    for (DirtyMask& m : s_stale) m.add(f.dirty);
  const int x = pickBack(plain);
  uint16_t* dst = s_fb[x];
  // The same overlays already on x, with nothing new from LVGL under them: keep those pixels.
  const bool keep = plain && s_fbFxValid[x] && dotsKey(f) == s_fbDots[x] &&
                    !memcmp(s_fbOverlays[x], f.overlays, sizeof(f.overlays)) && !intersects(s_stale[x], s_effects[x]);
  if (keep) {
    s_bare = f;
    for (OverlayRun& r : s_bare.overlays) r = {};
    s_bare.dotAlpha = 0;
    if (!frameBuildDirty(s_bare, dst, s_stale[x])) frameBuild(f, dst, 0);
  } else if (plain) {
    DirtyMask dirty = s_stale[x];
    dirty.add(s_effects[x]);
    dirty.add(f.effectDirty);
    if (!frameBuildDirty(f, dst, dirty)) frameBuild(f, dst, 0);
  } else {
    frameBuild(f, dst, 0);
  }
  // A timed-out LVGL lease may have mixed two frames: still show it, rebuild fully next time.
  const bool complete = frameReleaseOverlays(f);
  s_effects[x] = f.effectDirty;
  memcpy(s_fbOverlays[x], f.overlays, sizeof(f.overlays));
  s_fbDots[x] = dotsKey(f);
  s_fbFxValid[x] = plain && complete;
  if (plain && complete) s_stale[x].clear();
  else s_stale[x].full = true;
  const int64_t built = esp_timer_get_time();
  if (!plain) s_buildUs = (s_buildUs * 3 + (uint32_t)(built - f0)) / 4;
  if (f.releaseLv) frameReleaseLv();
  settle();
  int64_t now = esp_timer_get_time();
  // An animation frame built early waits for the refresh it was drawn for.
  for (int k = 0; k < 3 && f.showAtUs && vsyncAfter(now) + PERIOD_US / 2 < f.showAtUs; k++) {
    waitRefresh();
    now = esp_timer_get_time();
  }
  const int64_t v = lastVsyncUs();
  if (v && now - v < 3 * PERIOD_US && (now - v) % PERIOD_US > PERIOD_US - SWAP_GUARD_US) {
    waitRefresh();
    now = esp_timer_get_time();
  }
  // Writes the cache back and selects dst for the next refresh. The flag goes
  // up after it: a refresh ending in between only costs one frame.
  esp_lcd_panel_draw_bitmap(s_dpi, 0, 0, NATIVE_W, NATIVE_H, dst);
  if (s_ringOn) ringShow(dst);
  s_swapFb = x;
  s_swapPending = true;
  s_pending = x;
  s_shownUs = vsyncAfter(now);
  const int64_t end = esp_timer_get_time();
  frameFinished(f, f0, (uint32_t)(built - f0), (uint32_t)(end - built), (uint32_t)(end - f0));
  danim(DA_FRAME, f.showAtUs ? (int32_t)((s_shownUs - f.showAtUs) / 100) : -999999, (int32_t)(s_shownUs - end),
        (int32_t)(f.showAtUs % 1000000000), (int32_t)(end - f0));
}

void resetPanel() {
  pinMode(BOARD_LCD_RST, OUTPUT);
  digitalWrite(BOARD_LCD_RST, LOW);
  delay(10);
  digitalWrite(BOARD_LCD_RST, HIGH);
  delay(BOARD_LCD_RST_WAIT_MS);
}

bool fail(const char* step, esp_err_t e) {
  Serial.printf("Deck panel: DSI %s failed: %s\n", step, esp_err_to_name(e));
  return false;
}

}  // namespace

int64_t transportLastSyncUs() { return 0; }

// The refresh after the build, and never the one the frame before it takes.
int64_t transportPresentUs(int64_t nowUs) {
  if (!lastVsyncUs()) return 0;
  const int64_t t = vsyncAfter(nowUs + s_buildUs + SWAP_GUARD_US);
  return t > s_shownUs ? t : s_shownUs + PERIOD_US;
}

bool transportBackToBack() { return !s_ringOn; }

bool panelScanRingOption() {
#if CONFIG_LCD_DSI_ISR_CACHE_SAFE
  return false;  // the driver restarts the scan with the cache off: no flash, no ring
#else
  return true;
#endif
}

int64_t transportOverlayPresentUs(int64_t nowUs) {
  if (!lastVsyncUs()) return 0;
  const int64_t t = vsyncAfter(nowUs + SWAP_GUARD_US + 2000);
  return std::max(t, s_shownUs + PERIOD_US);
}

int64_t transportAnimTargetUs(int64_t nowUs, int64_t* periodUs) {
  if (!lastVsyncUs()) return 0;
  *periodUs = PERIOD_US;
  return vsyncAfter(nowUs + ANIM_LEAD_US);
}

bool transportBegin() {
#if defined(BOARD_LCD_EN_1V8)
  pinMode(BOARD_LCD_EN_1V8, OUTPUT);
  digitalWrite(BOARD_LCD_EN_1V8, HIGH);
  delay(30);
  pinMode(BOARD_LCD_EN_3V3, OUTPUT);
  digitalWrite(BOARD_LCD_EN_3V3, HIGH);
  delay(10);
#endif
  esp_ldo_channel_handle_t ldo = nullptr;
  esp_ldo_channel_config_t lc = {};
  lc.chan_id = BOARD_DSI_LDO_CHAN;
  lc.voltage_mv = BOARD_DSI_LDO_MV;
  esp_err_t e = esp_ldo_acquire_channel(&lc, &ldo);
  if (e != ESP_OK) return fail("PHY power", e);

  if (!BOARD_LCD_RST_AFTER_BUS) resetPanel();

  esp_lcd_dsi_bus_config_t bc = {};
  bc.bus_id = 0;
  bc.num_data_lanes = BOARD_DSI_LANES;
  bc.lane_bit_rate_mbps = BOARD_DSI_LANE_MBPS;  // phy_clk_src 0: the silicon-revision default
  esp_lcd_dsi_bus_handle_t bus = nullptr;
  if ((e = esp_lcd_new_dsi_bus(&bc, &bus)) != ESP_OK) return fail("bus", e);

  esp_lcd_dbi_io_config_t ioc = {};
  ioc.virtual_channel = 0;
  ioc.lcd_cmd_bits = 8;
  ioc.lcd_param_bits = 8;
  esp_lcd_panel_io_handle_t io = nullptr;
  if ((e = esp_lcd_new_panel_io_dbi(bus, &ioc, &io)) != ESP_OK) return fail("command io", e);
  if (BOARD_LCD_RST_AFTER_BUS) resetPanel();
#if defined(BOARD_LCD_LOG_ID)
  // IDF waits for the answer with no timeout: a log ending here = a silent panel.
  Serial.println("Deck panel: reading id");
  Serial.flush();
  uint8_t id[3] = {};
  e = esp_lcd_panel_io_rx_param(io, 0x04, id, sizeof(id));
  Serial.printf("Deck panel: id %02X %02X %02X (%s)\n", id[0], id[1], id[2], esp_err_to_name(e));
#endif

  esp_lcd_dpi_panel_config_t pc = {};
  pc.virtual_channel = 0;
  pc.dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT;
  pc.dpi_clock_freq_mhz = BOARD_DPI_CLK_MHZ;
  pc.pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB565;
  pc.num_fbs = NFB;
  pc.video_timing.h_size = NATIVE_W;
  pc.video_timing.v_size = NATIVE_H;
  pc.video_timing.hsync_pulse_width = BOARD_DPI_HSYNC;
  pc.video_timing.hsync_back_porch = BOARD_DPI_HBP;
  pc.video_timing.hsync_front_porch = BOARD_DPI_HFP;
  pc.video_timing.vsync_pulse_width = BOARD_DPI_VSYNC;
  pc.video_timing.vsync_back_porch = BOARD_DPI_VBP;
  pc.video_timing.vsync_front_porch = BOARD_DPI_VFP;
  if ((e = esp_lcd_new_panel_dpi(bus, &pc, &s_dpi)) != ESP_OK) return fail("DPI panel", e);

  for (const InitCmd& c : INIT_CMDS) {
    if ((e = esp_lcd_panel_io_tx_param(io, c.cmd, c.len ? c.data : nullptr, c.len)) != ESP_OK)
      return fail("init command", e);
    if (c.delayMs) delay(c.delayMs);
  }
  if ((e = esp_lcd_panel_init(s_dpi)) != ESP_OK) return fail("video start", e);

  // Both come zeroed (black); the driver scans framebuffer 0 first.
  void* fb[NFB] = {};
  if ((e = esp_lcd_dpi_panel_get_frame_buffer(s_dpi, NFB, &fb[0], &fb[1], &fb[2])) != ESP_OK)
    return fail("framebuffers", e);
  for (int k = 0; k < NFB; k++) {
    s_fb[k] = (uint16_t*)fb[k];
    s_stale[k].clear();
    s_stale[k].full = true;
  }

  prefetchBegin();
  s_swapped = xSemaphoreCreateBinary();
  esp_lcd_dpi_panel_event_callbacks_t cbs = {};
  cbs.on_refresh_done = onRefreshDone;
  if ((e = esp_lcd_dpi_panel_register_event_callbacks(s_dpi, &cbs, nullptr)) != ESP_OK)
    return fail("callbacks", e);
  // The ring guards against flash-write flashes but costs every second refresh (30 fps).
  if (!panelScanRingOption()) Serial.println("Deck panel: cache-safe DSI ISR, scan ring off");
  else if (advSettings.smoothDisplay) Serial.println("Deck panel: smooth display, scan ring off");
  else ringBegin(fb);
  return true;
}

void transportTask(void*) {
  Frame cur = {};
  bool backToBack = false;
  for (;;) {
    if (quiesceRequested()) quiesceAck();  // nothing is held between frames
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

#endif  // BOARD_DISPLAY_MIPI_DSI
