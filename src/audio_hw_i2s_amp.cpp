// Plain I2S amplifier (NS4168): no codec, and the amp wakes by itself when
// BCLK starts. BOARD_AMP_EN = its CTRL pin, on boards that wire it to a GPIO.
#include "board.h"
#if defined(BOARD_AUDIO_I2S_AMP)
#include "audio_hw.h"

bool audioHwStart(uint32_t) {
#if defined(BOARD_AMP_EN)
  pinMode(BOARD_AMP_EN, OUTPUT);
  digitalWrite(BOARD_AMP_EN, HIGH);
#endif
  return true;
}

void audioHwStop() {
#if defined(BOARD_AMP_EN)
  digitalWrite(BOARD_AMP_EN, LOW);
#endif
}

#endif  // BOARD_AUDIO_I2S_AMP
