// Statecons animated state icons: the pack on LittleFS, a player per tile and
// a small compositor. Format and playback rules: Statecons SPEC.md.
#ifndef DECK_STATECONS_H
#define DECK_STATECONS_H

#include <Arduino.h>

namespace deck {

const char* sconsPath();
constexpr size_t SCONS_MAX_BYTES = 2 * 1024 * 1024;  // held in PSRAM; LittleFS keeps the old pack during an upload
struct SconsPack;
// Reads and checks a pack into PSRAM, next to the one in use; null and err when it is bad.
SconsPack* sconsRead(const char* path, String& err);
void sconsDrop(SconsPack* pack);
// Makes a read pack the one in use and frees the last one: its players must be gone.
void sconsUse(SconsPack* pack);
size_t sconsCount();
size_t sconsFileSize();
uint32_t sconsVersion();  // hash of the file, changes with its content
bool sconsHas(const String& id);
bool sconsInfo(size_t i, String& id, String& title);

// Where an icon's state comes from: its HA domain, the state words, and the attribute
// read in place of the state ("hvac_action"), "" = none.
struct SconsHa {
  String domain, stateFrom, rest, active;
};
bool sconsReadsAttr(const SconsHa& ha, const String& domain);
bool sconsStateActive(const SconsHa& ha, const String& domain, const String& state, const String& hvacAction);

struct SconsPlayer;
SconsPlayer* sconsCreate(const String& id, bool active);
void sconsFree(SconsPlayer* p);
const SconsHa& sconsHa(const SconsPlayer* p);
// Ends what runs in the rest pose of the state it is in.
void sconsSettle(SconsPlayer* p);
// animate = false jumps to the rest pose of the new state.
void sconsSetActive(SconsPlayer* p, bool active, bool animate);
// Moves playback on by ms; true when the icon looks different.
bool sconsAdvance(SconsPlayer* p, uint32_t ms);
// A transition or a loop is running.
bool sconsMoving(const SconsPlayer* p);
// A transition is running (not only a loop).
bool sconsPlaying(const SconsPlayer* p);
// The current pose into px * px ARGB8888, premultiplied, LVGL byte order.
void sconsRender(const SconsPlayer* p, uint8_t* argb, int px, uint32_t offRgb, uint32_t accentRgb);
// Renders since the last call, their average and longest time; resets.
void sconsStats(uint32_t& renders, uint32_t& avgUs, uint32_t& maxUs);

}  // namespace deck

#endif  // DECK_STATECONS_H
