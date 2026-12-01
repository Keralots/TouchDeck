#ifndef DECK_TOF_H
#define DECK_TOF_H

#include <Arduino.h>

// Optional VL53L0X time-of-flight distance sensor on its own I2C bus (Wire1;
// touch keeps the global Wire). Feeds presenceNow() in deck_ui_presence.cpp:
// approaching wakes the display through the existing presence pipeline, no
// wake logic lives here. Disabled by default; while disabled no I2C traffic,
// no sensor init, no loop cost beyond one boolean check.

// Called once in setup() next to initHaptic(); safe when disabled.
void tofBegin();
// Re-read tofSettings: stop the old sensor/bus if it was on, re-init if now
// enabled. Safe to call when disabled. The web save handler calls it.
void applyTofSettings();
// Non-blocking; call once per loop pass after displayTick().
void tofTick();
// Hysteresis presence state only (delayed_on/delayed_off, streak, staleness,
// inactivity already applied). False while disabled.
bool tofPresent();
// Current filtered distance in cm for diagnostics; -1 when no valid reading.
float tofDistanceCm();
// Learned baseline in cm (-1 = none yet) and total valid frames, for the
// portal presence debug JSON.
float tofBaselineCm();
uint32_t tofFrameCount();

#endif  // DECK_TOF_H
