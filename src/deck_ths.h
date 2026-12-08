#ifndef DECK_THS_H
#define DECK_THS_H

#include <Arduino.h>

// Optional DHT22/DHT11 temperature + humidity sensor on one GPIO
// (tempHumSettings, portal Hardware > Temperature & humidity). Namespace-free
// like haptic.h. Disabled by default; while disabled no pin is touched, no
// reads happen, no extra MQTT entities appear. A read takes tens of ms once
// per 30 s in loop context; failed reads keep the last good values, do not mark
// ready until the first success, and after a few in a row make thsStale() true
// so MQTT can publish the entities as unavailable instead of an old value forever.

// Called once in setup() next to initHaptic(); re-reads tempHumSettings.
// Safe when disabled (no pin touched). The web save handler calls it again
// to re-init; stop/restart safe.
void thsBegin();
// Call once per loop pass next to the other ticks. Reads at most every 30 s.
void thsTick();
// True once at least one successful read has happened since the last thsBegin().
bool thsReady();
// True once ready and then kFailLimit reads in a row failed: the sensor stopped answering.
bool thsStale();
// Last good readings; only meaningful when thsReady(). Celsius / percent RH.
float thsTempC();
float thsHum();

#endif  // DECK_THS_H
