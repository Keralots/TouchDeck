// VIEWE UEP4S070H1024V600C (ESP32-P4-SmartDisplay 7"): ESP32-P4NRW32 +
// ESP32-C6 (WiFi over ESP-Hosted SDIO), 7" JD9165BA 1024x600 MIPI-DSI, GT911
// touch, NS4168 amplifier, PDM mic, microSD, RS485, WS2812.
// Pins from the vendor schematic (12-Nov-2025) and BSP
// (github.com/VIEWESMART/7-1024X600-ESP32-P4-C6-TOUCH-DISPLAY, esp32_p4_s070_wba).
// Run on a rev 1.3 unit: picture, touch, WiFi, microSD. Not tried yet: speaker.
#ifndef BOARDS_VIEWE_P4_7_H
#define BOARDS_VIEWE_P4_7_H

#define BOARD_VARIANT "viewe_p4_7"
#include <sdkconfig.h>
#ifdef CONFIG_ESP32P4_SELECTS_REV_LESS_V3  // chip rev 1.x and 3.x need their own image
#define BOARD_RELEASE_SUFFIX "-viewe-p4-7-rev1"
#else
#define BOARD_RELEASE_SUFFIX "-viewe-p4-7"
#endif
#define BOARD_NAME "VIEWE_UEP4S070H1024V600C"
#define BOARD_HAS_ENCODER 1
#define BOARD_CLOCK_SMOOTH_TAIL 1  // as on the 7B

// --- WiFi: ESP32-C6 over ESP-Hosted SDIO (CLK 18, CMD 19, D0-D3 14-17,
// reset 54), the pins Arduino's esp32p4 variant already uses ---
#define BOARD_WIFI_ESP_HOSTED 1
#define BOARD_PANEL_FLUSH_CORE 0  // no WiFi on the P4 itself: core 1 stays for the loop

// --- Display: MIPI-DSI video mode (deck_panel_dsi.cpp) ---
#define BOARD_DISPLAY_MIPI_DSI 1
#define BOARD_PANEL_W 1024
#define BOARD_PANEL_H 600
#define BOARD_ROT_BASE 3  // native scan is landscape
#define BOARD_LCD_EN_1V8 4  // panel supplies, high = on, 1.8 V first
#define BOARD_LCD_EN_3V3 5
#define BOARD_LCD_RST 22
#define BOARD_LCD_RST_AFTER_BUS 1  // vendor order: DSI lanes up, then reset
#define BOARD_LCD_RST_WAIT_MS 120
#define BOARD_LCD_LOG_ID 1
#define BOARD_DSI_LDO_CHAN 3    // LDO_VO3 feeds the DSI PHY
#define BOARD_DSI_LDO_MV 2500
#define BOARD_DSI_LANES 2
#define BOARD_DSI_LANE_MBPS 600
// JD9165_1024_600_PANEL_60HZ_DPI_CONFIG of Espressif's esp_lcd_jd9165
#define BOARD_DPI_CLK_MHZ 50
#define BOARD_DPI_HSYNC 20
#define BOARD_DPI_HBP 136
#define BOARD_DPI_HFP 160
#define BOARD_DPI_VSYNC 2
#define BOARD_DPI_VBP 12
#define BOARD_DPI_VFP 20
// JD9165BA init from the vendor BSP; 0x30 picks the register page.
// {cmd, {data}, data length, delay ms after}.
// MADCTL 0x36: bit 0 and bit 1 mirror the scan, 0x03 = turned by 180
// (then set BOARD_PANEL_FLIP 1 for the touch).
#define BOARD_PANEL_FLIP 0
#define BOARD_DSI_INIT_CMDS                                                    \
  {0x36, {0x00}, 1, 0},                                                        \
  {0x30, {0x00}, 1, 0}, {0xF7, {0x49, 0x61, 0x02, 0x00}, 4, 0},                \
  {0x30, {0x01}, 1, 0}, {0x04, {0x0C}, 1, 0}, {0x05, {0x08}, 1, 0},            \
  {0x0B, {0x11}, 1, 0}, /* 2 lanes */                                          \
  {0x20, {0x04}, 1, 0}, {0x1F, {0x00}, 1, 0}, {0x23, {0x38}, 1, 0},            \
  {0x28, {0x18}, 1, 0}, {0x29, {0x29}, 1, 0}, {0x2A, {0x01}, 1, 0},            \
  {0x2B, {0x29}, 1, 0}, {0x2C, {0x01}, 1, 0},                                  \
  {0x30, {0x02}, 1, 0}, {0x00, {0x05}, 1, 0}, {0x01, {0x22}, 1, 0},            \
  {0x02, {0x08}, 1, 0}, {0x03, {0x12}, 1, 0}, {0x04, {0x16}, 1, 0},            \
  {0x05, {0x64}, 1, 0}, {0x06, {0x00}, 1, 0}, {0x07, {0x00}, 1, 0},            \
  {0x08, {0x78}, 1, 0}, {0x09, {0x00}, 1, 0}, {0x0A, {0x04}, 1, 0},            \
  {0x0B, {0x16, 0x17, 0x0B, 0x0D, 0x0D, 0x0D, 0x11, 0x10, 0x07, 0x07, 0x09}, 11, 0}, \
  {0x0C, {0x09, 0x1E, 0x1E, 0x1C, 0x1C, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D}, 11, 0}, \
  {0x0D, {0x0A, 0x05, 0x0B, 0x0D, 0x0D, 0x0D, 0x11, 0x10, 0x06, 0x06, 0x08}, 11, 0}, \
  {0x0E, {0x08, 0x1F, 0x1F, 0x1D, 0x1D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D}, 11, 0}, \
  {0x0F, {0x0A, 0x05, 0x0D, 0x0B, 0x0D, 0x0D, 0x11, 0x10, 0x1D, 0x1D, 0x1F}, 11, 0}, \
  {0x10, {0x1F, 0x08, 0x08, 0x06, 0x06, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D}, 11, 0}, \
  {0x11, {0x16, 0x17, 0x0D, 0x0B, 0x0D, 0x0D, 0x11, 0x10, 0x1C, 0x1C, 0x1E}, 11, 0}, \
  {0x12, {0x1E, 0x09, 0x09, 0x07, 0x07, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D}, 11, 0}, \
  {0x13, {0x00, 0x00, 0x00, 0x00}, 4, 0}, {0x14, {0x00, 0x00, 0x41, 0x41}, 4, 0}, \
  {0x15, {0x00, 0x00, 0x00, 0x00}, 4, 0}, {0x17, {0x00}, 1, 0},                \
  {0x18, {0x85}, 1, 0}, {0x19, {0x06, 0x09}, 2, 0}, {0x1A, {0x05, 0x08}, 2, 0}, \
  {0x1B, {0x0A, 0x04}, 2, 0}, {0x26, {0x00}, 1, 0}, {0x27, {0x00}, 1, 0},      \
  {0x30, {0x06}, 1, 0}, /* gamma */                                            \
  {0x12, {0x3F, 0x26, 0x27, 0x35, 0x2D, 0x34, 0x3F, 0x3F, 0x3F, 0x35, 0x2A, 0x20, 0x16, 0x08}, 14, 0}, \
  {0x13, {0x3F, 0x26, 0x28, 0x35, 0x27, 0x29, 0x29, 0x2F, 0x35, 0x2F, 0x26, 0x20, 0x16, 0x08}, 14, 0}, \
  {0x30, {0x0A}, 1, 0}, {0x02, {0x4F}, 1, 0}, {0x0B, {0x40}, 1, 0},            \
  {0x30, {0x0D}, 1, 0}, {0x0D, {0x04}, 1, 0}, {0x10, {0x0C}, 1, 0},            \
  {0x11, {0x0C}, 1, 0}, {0x12, {0x0C}, 1, 0}, {0x13, {0x0C}, 1, 0},            \
  {0x30, {0x00}, 1, 0}, {0x11, {}, 0, 120}, {0x29, {}, 0, 20}
#define BOARD_BACKLIGHT_PIN 23  // LP3321 PWM input
#define BOARD_BACKLIGHT_ACTIVE_LOW 0
#define BOARD_BACKLIGHT_FREQ 5000  // vendor BSP

// --- Deck grid: same panel size as the Waveshare 7B ---
#define BOARD_GRID_MAX 10
#define BOARD_GRID_LANDSCAPE_COLS 8
#define BOARD_GRID_LANDSCAPE_ROWS 6
#define BOARD_GRID_PORTRAIT_COLS 5
#define BOARD_GRID_PORTRAIT_ROWS 9
#define BOARD_GRID_PICK_LANDSCAPE_COLS 8
#define BOARD_GRID_PICK_LANDSCAPE_ROWS 6
#define BOARD_GRID_PICK_PORTRAIT_COLS 6
#define BOARD_GRID_PICK_PORTRAIT_ROWS 9
#define BOARD_MAX_PAGE_TILES 48
#define BOARD_MEDIA_ART_MAX 400
#define BOARD_WALL_ROOM_FROM_PAGES 0  // 32 MB PSRAM

// --- Touch: GT911, polled (deck_touch_gt911.cpp) ---
// INT is GPIO 21 and RST GPIO 20; the vendor BSP drives neither.
#define BOARD_TOUCH_GT911 1
#define BOARD_TOUCH_SDA 7
#define BOARD_TOUCH_SCL 8
#define BOARD_TOUCH_INT -1

// --- Audio: NS4168 I2S amplifier, no codec, no MCLK (audio_hw_i2s_amp.cpp) ---
#define BOARD_AUDIO_I2S_AMP 1
#define BOARD_I2S_MCLK -1
#define BOARD_I2S_BCLK 33
#define BOARD_I2S_WS 32
#define BOARD_I2S_DOUT 34
#define BOARD_AMP_EN 31  // CTRL: low = shutdown, high = plays one channel
#define BOARD_AUDIO_WAKE_MS 30  // the Guition's NS4168 values, not tuned here
#define BOARD_AUDIO_KEEP_ON_MS 1500
#define BOARD_AUDIO_MAX_GAIN_PCT 100
// The PDM mic (MSM261D, CLK 26, DATA 27) has no driver: no AI agent.

// --- microSD: 4-bit SD on slot 0 (IO MUX pins), card IO from LDO_VO4 ---
#define BOARD_SD_SLOT 0
#define BOARD_SD_WIDTH 4
#define BOARD_SD_CLK 43
#define BOARD_SD_CMD 44
#define BOARD_SD_D0 39
#define BOARD_SD_D1 40
#define BOARD_SD_D2 41
#define BOARD_SD_D3 42
#define BOARD_SD_LDO_CHAN 4
#define BOARD_SD_POWER_PIN 45
#define BOARD_SD_POWER_ON_LEVEL 0
#define BOARD_SD_HAS_SPI 0

// The card has dedicated pins (always reserved below).
inline bool boardSdPin(uint8_t) { return false; }

// Free on the headers: 3, 9, 10, 28, 29, 46-53. LDO_VO4 (the card's IO
// supply) also powers 46-48.
inline bool boardPinReserved(uint8_t pin, bool) {
  if (pin <= 1) return true;                           // 32 kHz crystal
  if (pin >= 4 && pin <= 6) return true;               // panel power, C6 GPIO2
  if (pin == 7 || pin == 8) return true;               // I2C
  if (pin >= 11 && pin <= 13) return true;             // RS485, panel TE
  if (pin >= 14 && pin <= 19) return true;             // ESP32-C6 SDIO
  if (pin >= 20 && pin <= 23) return true;             // touch RST/INT, panel reset, backlight
  if (pin == 24 || pin == 25) return true;             // USB serial/JTAG
  if (pin == 26 || pin == 27) return true;             // PDM mic
  if (pin >= 30 && pin <= 34) return true;             // WS2812, amplifier
  if (pin >= 35 && pin <= 38) return true;             // boot straps, UART0 (USB bridge)
  if (pin >= 39 && pin <= 45) return true;             // microSD + its power
  if (pin == 54) return true;                          // ESP32-C6 reset
  return false;
}

#endif  // BOARDS_VIEWE_P4_7_H
