// Firmware of the WiFi co-processor (ESP32-C6 over ESP-Hosted). The version this
// build expects is part of the image (coproc/), so updating needs no network:
// factory firmware can be too old to join one.
#ifndef COPROC_UPDATE_H
#define COPROC_UPDATE_H

#include <Arduino.h>

// The chip answers and runs older firmware than this build expects. Newer is fine.
bool coprocOutdated();
// "2.4.3" on the chip and "2.12.3" in this build.
void coprocVersions(String& installed, String& expected);

// WiFi setup screen: offer the update first. "Later" lasts until the restart.
bool coprocOfferPending();
void coprocOfferDismiss();

// Ask for the update; the web server's loop pass takes the request and runs it.
void coprocRequest();
bool coprocTakeRequest();

// Write the built-in firmware to the chip. Blocks the caller. True = written:
// WiFi needs a restart of the deck now.
bool coprocInstall(void (*progress)(uint32_t done, uint32_t total), String& err);

#endif  // COPROC_UPDATE_H
