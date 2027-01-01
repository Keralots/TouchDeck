// Boards whose codec has no driver yet: every sound request fails cleanly.
#include "board.h"
#if defined(BOARD_AUDIO_NONE)
#include "audio_hw.h"

bool audioHwStart(uint32_t) { return false; }
void audioHwStop() {}

#endif  // BOARD_AUDIO_NONE
