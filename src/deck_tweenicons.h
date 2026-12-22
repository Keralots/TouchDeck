// Tweenicons animated state icons: the pack on LittleFS, a player per tile and
// a small compositor. Format and playback rules: Tweenicons SPEC.md.
#ifndef DECK_TWEENICONS_H
#define DECK_TWEENICONS_H

#include <Arduino.h>

namespace deck {

const char* tweenPath();
constexpr size_t TWEEN_MAX_BYTES = 2 * 1024 * 1024;  // LittleFS keeps the old pack during an upload
struct TweenPack;
// Reads a pack's index, next to the one in use; null and err when it is bad. everyIcon:
// unpacks and checks each icon too. The icons themselves stay on flash, compressed.
TweenPack* tweenRead(const char* path, bool everyIcon, String& err);
void tweenDrop(TweenPack* pack);
// Makes a read pack the one in use and frees the last one: its players must be gone.
// The pack must be at tweenPath() by now: icons are read from there.
void tweenUse(TweenPack* pack);
// Frees the unpacked icons no player uses.
void tweenTrim();
size_t tweenCount();
size_t tweenLoaded();  // icons unpacked in PSRAM
size_t tweenFileSize();
uint32_t tweenVersion();  // hash of the file, changes with its content
bool tweenHas(const String& id);

// Where an icon's state comes from: its HA domain, the state words, and the attribute
// read in place of the state ("hvac_action"), "" = none.
struct TweenHa {
  String domain, stateFrom, rest, active;
};
bool tweenReadsAttr(const TweenHa& ha, const String& domain);
bool tweenStateActive(const TweenHa& ha, const String& domain, const String& state, const String& hvacAction);

struct TweenPlayer;
// px: the size it will be drawn at; tweenFit when that grows.
TweenPlayer* tweenCreate(const String& id, bool active, int px);
void tweenFit(TweenPlayer* p, int px);
void tweenFree(TweenPlayer* p);
const TweenHa& tweenHa(const TweenPlayer* p);
// Ends what runs in the rest pose of the state it is in.
void tweenSettle(TweenPlayer* p);
// animate = false jumps to the rest pose of the new state.
void tweenSetActive(TweenPlayer* p, bool active, bool animate);
// Moves playback on by ms; true when the icon looks different.
bool tweenAdvance(TweenPlayer* p, uint32_t ms);
// A transition or a loop is running.
bool tweenMoving(const TweenPlayer* p);
// A transition is running (not only a loop).
bool tweenPlaying(const TweenPlayer* p);
// The current pose into px * px ARGB8888, premultiplied, LVGL byte order.
void tweenRender(const TweenPlayer* p, uint8_t* argb, int px, uint32_t offRgb, uint32_t accentRgb);
// Renders since the last call, their average and longest time; resets.
void tweenStats(uint32_t& renders, uint32_t& avgUs, uint32_t& maxUs);

}  // namespace deck

#endif  // DECK_TWEENICONS_H
