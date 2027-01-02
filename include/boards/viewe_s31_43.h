// VIEWE PLCM-UES31S043H800V480C-U: ESP32-S31-WROOM-3 N16R16V, 4.3" ST7262
// 800x480 over 24-bit RGB (wired as RGB666), GT911 touch, ES8389 codec with
// two NS4150B amplifiers, microSD, RS485, CAN, WS2812, four ADC keys.
// Pins and timing from the vendor BSP 1.0.2
// (github.com/VIEWESMART/Viewe-esp32-components, bsp_ues31s043h800v480c_u);
// first run on hardware 2027-01-01. Built with platformio-s31.ini.
#ifndef BOARDS_VIEWE_S31_43_H
#define BOARDS_VIEWE_S31_43_H

#define BOARD_VARIANT "viewe_s31_43"
#define BOARD_RELEASE_SUFFIX "-viewe-s31-43"
#define BOARD_NAME "VIEWE_UES31S043H800V480C"

// --- Display: RGB panel scanned from PSRAM (deck_panel_rgb.cpp) ---
#define BOARD_DISPLAY_RGB 1
#define BOARD_PANEL_W 800
#define BOARD_PANEL_H 480
#define BOARD_ROT_BASE 3  // native scan is landscape
#define BOARD_RGB_PCLK_MHZ 22  // ~54 Hz with the timing below
#define BOARD_RGB_HSYNC 4
#define BOARD_RGB_HBP 8
#define BOARD_RGB_HFP 8
#define BOARD_RGB_VSYNC 4
#define BOARD_RGB_VBP 8
#define BOARD_RGB_VFP 8
#define BOARD_RGB_BOUNCE_LINES 0  // scanned straight from PSRAM, which has its own bus
#define BOARD_RGB_PIN_PCLK 40
#define BOARD_RGB_PIN_HSYNC 44
#define BOARD_RGB_PIN_VSYNC 45
#define BOARD_RGB_PIN_DE 43
// B0..B7, G0..G7, R0..R7; the two low bits of each are not wired.
#define BOARD_RGB_DATA_PINS                                                    \
  -1, -1, 14, 15, 16, 17, 18, 19, -1, -1, 8, 9, 10, 11, 12, 13, -1, -1, 2, 3, 4, 5, 6, 7
#define BOARD_BACKLIGHT_PIN 39
#define BOARD_BACKLIGHT_ACTIVE_LOW 0
#define BOARD_BACKLIGHT_FREQ 25000  // vendor BSP
#define BOARD_BACKLIGHT_HOLD_ON_RESTART 1

// --- Deck grid: cells about the 7B's size in mm ---
#define BOARD_GRID_MAX 6
#define BOARD_GRID_LANDSCAPE_COLS 5
#define BOARD_GRID_LANDSCAPE_ROWS 3
#define BOARD_GRID_PORTRAIT_COLS 3
#define BOARD_GRID_PORTRAIT_ROWS 5
#define BOARD_GRID_PICK_LANDSCAPE_COLS 6
#define BOARD_GRID_PICK_LANDSCAPE_ROWS 4
#define BOARD_GRID_PICK_PORTRAIT_COLS 4
#define BOARD_GRID_PICK_PORTRAIT_ROWS 6
#define BOARD_MAX_PAGE_TILES 24
#define BOARD_MEDIA_ART_MAX 300
#define BOARD_WALL_ROOM_FROM_PAGES 1  // 16 MB PSRAM

// --- Touch: GT911, polled (deck_touch_gt911.cpp) ---
#define BOARD_TOUCH_GT911 1
#define BOARD_TOUCH_SDA 0
#define BOARD_TOUCH_SCL 1
#define BOARD_TOUCH_INT -1  // GPIO 38, not used by the vendor BSP

// --- Audio: ES8389 on the touch bus (audio_hw_es8389.cpp), two amplifiers ---
#define BOARD_AUDIO_ES8389 1
#define BOARD_CODEC_ADDR 0x10  // the vendor's 0x20 is the 8-bit form
#define BOARD_I2S_MCLK -1      // GPIO 48, not used: the codec runs from BCLK
#define BOARD_I2S_BCLK 49
#define BOARD_I2S_WS 50
#define BOARD_I2S_DOUT 51
#define BOARD_AMP_EN 47
#define BOARD_AUDIO_WAKE_MS 200  // as on the 7B
#define BOARD_AUDIO_KEEP_ON_MS 30000
#define BOARD_AUDIO_MAX_GAIN_PCT 70

// --- microSD: 4-bit SD on slot 0 ---
// Card power: GPIO 57 low = on (schematic V1.1), 60 in the README. Not driven: the
// tested board has it always on.
#define BOARD_SD_SLOT 0
#define BOARD_SD_WIDTH 4
#define BOARD_SD_CLK 24
#define BOARD_SD_CMD 25
#define BOARD_SD_D0 20
#define BOARD_SD_D1 21
#define BOARD_SD_D2 22
#define BOARD_SD_D3 23
#define BOARD_SD_HAS_SPI 0

inline bool boardSdPin(uint8_t) { return false; }  // dedicated pins, always reserved

// Free on the header: 33, 34, 55, 56.
inline bool boardPinReserved(uint8_t pin, bool) {
  return !(pin == 33 || pin == 34 || pin == 55 || pin == 56);
}

#endif  // BOARDS_VIEWE_S31_43_H
