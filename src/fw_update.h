// Firmware versions: install a release from GitHub, go back to the firmware in
// the other app slot, confirm a new build once it runs, and keep a copy of the
// layout per app slot (older firmware rejects tiles it does not know).
#ifndef FW_UPDATE_H
#define FW_UPDATE_H

#include <Arduino.h>
#include <ArduinoJson.h>

// setup(): notes which version runs in this app slot.
void fwBegin();
// loop(): a new build is kept after its first minute. Before that a crash or
// power loss makes the bootloader return to the previous one.
void fwTick();
// Keep the running build now: before a deliberate restart.
void fwConfirm();
// True until then. No other firmware may be written or picked meanwhile: the
// other slot is the only one known to work.
bool fwPending();

// Copy the layout for the running slot, before another version starts.
void fwKeepLayout();
// {"version", "deck"} of a slot ("app0" / "app1"), empty when there is none.
String fwLayoutCopy(const String& slot);

// "previous" (firmware in the other slot) and "layouts" (stored copies).
void fwStatusJson(JsonObject out);
// Make the other slot's firmware start at the next restart.
bool fwBootPrevious(String& err);

// Release files of this board: "TouchDeck-v<version><suffix>-ota.bin".
// nullptr on a board without releases.
const char* fwReleaseSuffix();
// Download, check against the SHA-256 and activate. Blocks the caller; the
// running firmware stays when it fails.
bool fwInstallRelease(const String& version, const String& sha256, void (*progress)(uint32_t done, uint32_t total),
                      String& err);

#endif  // FW_UPDATE_H
