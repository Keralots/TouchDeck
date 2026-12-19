// MJPEG camera stream for the camera card (#24). One task streams one source at a
// time, decodes into two PSRAM buffers and hands the newest complete frame to the UI.
#ifndef DECK_CAMERA_H
#define DECK_CAMERA_H

#include <Arduino.h>

namespace deck {

enum CamStatus : uint8_t { CAM_IDLE = 0, CAM_CONNECTING, CAM_LIVE, CAM_STALLED };

// url: Home Assistant's camera_proxy_stream; token: the Bearer token for it.
// stillUrl: proxy still used by fallback mode, empty = no fallback (#24).
struct CamSource {
  String url, token, stillUrl;
};

// Start streaming, the picture fitted into targetW x targetH (smaller when PSRAM is
// short) at maxFps. One stream deck-wide: starting while one runs replaces it, and
// the picture camLatestFrame gave must be off the screen first. False only when the
// task cannot be created.
bool camStart(const CamSource& src, int targetW, int targetH, int maxFps);
// Voids the frames: take the picture off the screen first. The buffers are freed a
// moment later. Safe when nothing runs.
void camStop();
// After camStop: waits until the buffers are freed, at most this long.
void camWaitFree(uint32_t ms);
// A w x h RGB565 picture in horizontal strips of stripH rows, the last ones shorter or
// empty: PSRAM rarely has room for a whole one in one piece.
constexpr int CAM_STRIPS = 6;
struct CamFrame {
  const uint8_t* strip[CAM_STRIPS];
  int w, h, stripH;
  uint32_t gen;  // changes with every new frame
};
// The newest complete frame, false while there is none. It stays valid until a later
// call returns another gen, and until camStop returns.
bool camLatestFrame(CamFrame& out);
CamStatus camStatus();
// True once three stream attempts in a row have delivered no frame (or the task
// cannot even try), false again as soon as one frame is delivered. The card paints
// its failure state on this so a dead source is not a blank card (#24).
bool camStreamFailing();

}  // namespace deck

#endif  // DECK_CAMERA_H
