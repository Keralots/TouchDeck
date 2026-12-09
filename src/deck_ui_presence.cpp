// Deck UI: screen sleep and wake from presence (presenceSettings, Screen page).
#include "deck_ui_int.h"
#include "deck_tof.h"

namespace deckui {

bool s_present = false;     // an entity or PC says someone is there
uint32_t s_activeMs = 0;    // last touch, presence or wake request
uint32_t s_presenceEval = 0;
uint32_t s_presentMs = 0;   // last tick with presence, 0 = none since boot
bool s_sleepArmed = false;  // "Start screensaver" waits for the finger to lift
uint32_t s_sleepNowMs = 0;  // then asleep until a touch after this, 0 = off

bool presenceNow() {
  const PresenceSettings& p = presenceSettings;
  if (tofPresent()) return true;  // VL53L0X proximity wake; no wake logic duplicated here
  if (p.pc && pcAnyOnline()) return true;
  if (p.printing && printersJobActive()) return true;
  for (const String& id : p.entities) {
    HaEntity e;
    if (id.length() && haGetEntity(id, e) && e.known && (e.state == "on" || e.state == "home")) return true;
  }
  return false;
}

// New config: the timer starts again.
void presenceRestart() {
  s_activeMs = millis();
  s_sleepArmed = false;
  s_sleepNowMs = 0;
}

void presenceWake() {
  s_activeMs = millis();
  s_sleepArmed = false;
  s_sleepNowMs = 0;
  wakeDisplay();
}

void presenceSleepNow() {
  s_sleepArmed = true;
  s_presenceEval = 0;
}

void presenceTick() {
  const uint32_t now = millis();
  if (!s_activeMs) s_activeMs = now | 1;
  if (now - s_presenceEval < 250) return;
  s_presenceEval = now;
  const PresenceSettings& p = presenceSettings;
  const bool present = presenceNow();
  // Arrival also undoes a manual off; staying present only holds the timer.
  if (present && !s_present) presenceWake();
  s_present = present;
  if (present) {
    s_activeMs = now;
    s_presentMs = now | 1;
  }
  // Night wake holds for the sleep timer after presence ends.
  setNightWakePresence(present || (s_presentMs && p.sleepMin && now - s_presentMs < p.sleepMin * 60000UL));
  const uint32_t touch = touchLastActivity();
  if (touch && (int32_t)(touch - s_activeMs) > 0) s_activeMs = touch;
  if (s_sleepArmed && !touchIsDown()) {
    s_sleepArmed = false;
    s_sleepNowMs = now | 1;
  }
  if (s_sleepNowMs && touch && (int32_t)(touch - s_sleepNowMs) > 0) s_sleepNowMs = 0;
  // An open player card is a now-playing screen: it holds the sleep timer. So does a full
  // notification on a lit screen (#29); one shown asleep with "wake": false stays asleep.
  if (playerCardOpen() || (notifyFullOpen() && !idleSleepActive())) s_activeMs = now;
  const bool sleep = getScreenState() == SCREEN_DECK &&
                     (s_sleepNowMs || (p.sleepMin && now - s_activeMs >= p.sleepMin * 60000UL));
  if (!frameSleep(sleep)) setIdleSleep(sleep, sleepDimLevel(), sleepNightLevel());
}

uint8_t sleepDimLevel() { return (uint8_t)((presenceSettings.dimPct * 255 + 50) / 100); }

// The night level is an option of Dim; Screen off stays off.
int sleepNightLevel() {
  const PresenceSettings& p = presenceSettings;
  return p.dimPct && p.nightDimPct <= 100 ? (p.nightDimPct * 255 + 50) / 100 : -1;
}

}  // namespace deckui

using namespace deckui;

void deckPresenceWake() { presenceWake(); }

void deckPresenceApply() {
  haSetEntities(entityIds());
  presenceRestart();
}

void deckPresenceJson(JsonObject out) {
  const PresenceSettings& p = presenceSettings;
  out["present"] = s_present;
  out["asleep"] = idleSleepActive();
  out["idle_s"] = (millis() - s_activeMs) / 1000;
  out["sleep_min"] = p.sleepMin;
  // ToF proximity diagnostics (deck_tof): live distance/baseline/frame flow.
  out["tof_present"] = tofPresent();
  out["tof_cm"] = tofDistanceCm();
  out["tof_base_cm"] = tofBaselineCm();
  out["tof_frames"] = tofFrameCount();
  JsonObject states = out["states"].to<JsonObject>();
  for (const String& id : p.entities) {
    if (!id.length()) continue;
    HaEntity e;
    states[id] = haGetEntity(id, e) && e.known ? e.state : String("?");
  }
}
