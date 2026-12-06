// Optional VL53L0X time-of-flight proximity sensor on Wire1 (its own SDA/SCL;
// touch keeps the global Wire on its pins). Non-blocking presence state
// machine feeding presenceNow(); see deck_tof.h.
#include "deck_tof.h"

#include <Wire.h>

#include "VL53L0X.h"
#include "board.h"
#include "deck_touch.h"
#include "deck_ui.h"
#include "led.h"
#include "settings.h"

namespace {

// --- ported from proven ESPHome presence config ---
// I2C: own bus, bounded like touch.
constexpr uint32_t kI2cFreqHz = 400000;
constexpr uint16_t kI2cTimeoutMs = 5;
constexpr uint8_t kTofAddr = 0x29;          // VL53L0X default address
// ST's no-target sentinel: returned when nothing reflects within range. It is
// NOT a distance - ESPHome drops these as NaN; treat them the same, or the
// baseline learns "empty" and the jump filter rejects every real reading.
constexpr uint16_t kNoTargetMm = 8190;
// Ranging: continuous mode, 120 ms timing budget (~15 Hz free-run).
constexpr uint32_t kTimingBudgetUs = 120000;
constexpr uint16_t kPhantomMm = 30;         // ignore phantom <=30 mm readings
constexpr uint32_t kPollMs = 20;            // data-ready check: one I2C read, a frame per ~120 ms
// Staleness: no valid frame for >900 ms => not present.
constexpr uint32_t kStaleMs = 900;
// Fresh-after-gap wake (ESPHome's pre-wake): the first real reading after a
// gap this long, within kWakeMaxMm - someone arrived. The empty scene is
// often beyond sensor range (no baseline exists), so arrival must not wait
// for the drop path.
constexpr uint32_t kFreshGapMs = 800;
constexpr uint16_t kWakeMaxMm = 1200;   // wake only on arrivals within 1.2 m
// Valid-frame streak >=2 before presence can turn on; reset after 250 ms
// without a valid frame.
constexpr uint32_t kStreakGapMs = 250;
constexpr uint8_t kStreakMin = 2;
// Fast stream (per sample): median of window 3, then reject jumps >250 mm
// vs previous accepted value (skip that sample).
constexpr size_t kFastWindow = 3;
constexpr uint16_t kJumpMm = 250;
// Baseline: median of window 21 over raw samples, FROZEN while present;
// keep last good baseline for when the filtered stream has no new value.
constexpr size_t kBaselineWindow = 21;
// Presence on drop = baseline - fast (cm): ON at >=3.5 cm; once ON stay ON
// until drop <2.0 cm (hysteresis).
constexpr float kOnCm = 3.5f;
constexpr float kOffCm = 2.0f;
// Reject fast readings <3 cm as phantom.
constexpr uint16_t kFastMinMm = 30;
// delayed_on ~160 ms, delayed_off 3500 ms (time-based).
constexpr uint32_t kDelayedOnMs = 160;
constexpr uint32_t kDelayedOffMs = 3500;
// Inactivity force-clear: while present, neither distance moved >=10 mm nor
// the screen touched for 10 s => clear presence AND suppress re-triggering
// for 6 s so the baseline can relearn the empty scene.
constexpr uint32_t kInactivityMs = 10000;
constexpr uint16_t kMoveMm = 10;
constexpr uint32_t kSuppressMs = 6000;

VL53L0X s_sensor;
bool s_active = false;          // sensor initialized and streaming
bool s_present = false;         // hysteresis presence output

// Fast stream window (raw mm, already phantom-filtered).
uint16_t s_fast[kFastWindow];
size_t s_fastCount = 0;
int32_t s_prevAcceptedMm = -1;  // previous accepted value; -1 = none

// Baseline window over raw samples (mm).
uint16_t s_base[kBaselineWindow];
size_t s_baseCount = 0;
float s_baselineMm = 0;         // current median; valid when s_baseCount > 0
float s_lastGoodBaselineMm = 0; // keep last good baseline when no new value

// Validity / staleness.
bool s_haveValid = false;       // any valid frame seen (and not yet stale)
uint32_t s_lastValidMs = 0;     // last valid frame
uint8_t s_streak = 0;           // consecutive valid frames
uint32_t s_frames = 0;          // total valid frames since init (diagnostics)
uint32_t s_pollMs = 0;          // last data-ready check

// Hysteresis condition + delayed timing.
bool s_cond = false;
uint32_t s_condSinceMs = 0;     // when s_cond last changed
uint32_t s_suppressUntilMs = 0; // inactivity re-trigger suppression

// Inactivity tracking (while present).
uint32_t s_lastActivityMs = 0;  // last movement >=kMoveMm or touch
uint32_t s_activityDistMm = 0;  // distance at last activity
bool s_activitySet = false;
uint32_t s_lastTouchSeenMs = 0; // last touchLastActivity() value seen

// Pololu exposes raw register access publicly; use it for a NON-BLOCKING
// read (readRangeContinuousMillimeters() would busy-wait for data ready).
constexpr uint8_t kRegResultInterruptStatus = VL53L0X::RESULT_INTERRUPT_STATUS;
constexpr uint8_t kRegResultRangeStatus = VL53L0X::RESULT_RANGE_STATUS;
constexpr uint8_t kRegSystemInterruptClear = VL53L0X::SYSTEM_INTERRUPT_CLEAR;

bool tofDataReady() {
  const uint8_t status = s_sensor.readReg(kRegResultInterruptStatus);
  if (s_sensor.last_status != 0) return false;  // I2C error
  if (status == 0xFF) return false;             // no byte received
  return (status & 0x07) != 0;
}

uint16_t readDistanceMm() {
  const uint16_t range = s_sensor.readReg16Bit(kRegResultRangeStatus + 10);
  s_sensor.writeReg(kRegSystemInterruptClear, 0x01);
  return range;
}

bool rawValid(uint16_t mm) {
  return mm != 0 && mm < kNoTargetMm && mm > kPhantomMm;  // invalid/zero/sentinel + phantom <=30 mm
}

// Median of `count` entries in `ring` (order independent).
uint16_t medianCopy(const uint16_t* ring, size_t count) {
  uint16_t tmp[kBaselineWindow];
  for (size_t i = 0; i < count; i++) tmp[i] = ring[i];
  for (size_t i = 1; i < count; i++) {  // insertion sort
    const uint16_t key = tmp[i];
    size_t j = i;
    while (j > 0 && tmp[j - 1] > key) {
      tmp[j] = tmp[j - 1];
      j--;
    }
    tmp[j] = key;
  }
  return count ? tmp[count / 2] : 0;
}

void pushSample(uint16_t* ring, size_t& count, size_t cap, uint16_t v) {
  if (count < cap) {
    ring[count++] = v;
    return;
  }
  memmove(ring, ring + 1, (cap - 1) * sizeof(uint16_t));  // sliding window
  ring[cap - 1] = v;
}

float baselineMm() {
  if (s_baseCount) return s_baselineMm;
  return s_lastGoodBaselineMm;  // last good baseline when no new value
}

void resetState() {
  s_present = false;
  s_fastCount = 0;
  s_prevAcceptedMm = -1;
  s_baseCount = 0;
  s_baselineMm = 0;
  s_lastGoodBaselineMm = 0;
  s_haveValid = false;
  s_lastValidMs = 0;
  s_streak = 0;
  s_cond = false;
  s_condSinceMs = millis();
  s_suppressUntilMs = 0;
  s_lastActivityMs = millis();
  s_activityDistMm = 0;
  s_activitySet = false;
  s_lastTouchSeenMs = deck::touchLastActivity();
}

void setPresent(bool present, uint32_t now) {
  if (s_present != present)
    Serial.printf("ToF: presence %s (base %.0f cm, fast %.0f cm)\n", present ? "ON" : "OFF",
                  baselineMm() / 10.0f, s_prevAcceptedMm >= 0 ? (float)s_prevAcceptedMm / 10.0f : -1.0f);
  s_present = present;
  if (present) {
    // Baseline freezes from here (never learn the person standing there).
    s_lastActivityMs = now;
    s_activityDistMm = s_prevAcceptedMm >= 0 ? (uint32_t)s_prevAcceptedMm : 0;
    s_activitySet = true;
  }
}

void forceClear(uint32_t now) {
  s_present = false;
  s_cond = false;
  s_condSinceMs = now;
  s_suppressUntilMs = now + kSuppressMs;  // baseline can relearn the empty scene
  s_lastActivityMs = now;
}

void updatePresence(uint32_t now) {
  if (!s_present) {
    if (s_cond && s_streak >= kStreakMin && now >= s_suppressUntilMs &&
        now - s_condSinceMs >= kDelayedOnMs)
      setPresent(true, now);
    return;
  }
  // Inactivity force-clear.
  if (now - s_lastActivityMs >= kInactivityMs) {
    forceClear(now);
    return;
  }
  if (!s_cond && now - s_condSinceMs >= kDelayedOffMs) setPresent(false, now);
}

void processSample(uint32_t now) {
  const uint16_t raw = readDistanceMm();
  if (!rawValid(raw)) return;  // invalid/zero/sentinel/phantom sample

  // First real reading after a gap = someone arrived (ESPHome's pre-wake).
  const bool freshAfterGap = (s_lastValidMs == 0) || (now - s_lastValidMs > kFreshGapMs);

  // Valid-frame streak; reset after kStreakGapMs without a valid frame.
  if (s_haveValid && now - s_lastValidMs > kStreakGapMs) s_streak = 0;
  s_lastValidMs = now;
  s_haveValid = true;
  if (s_streak < 0xFF) s_streak++;
  s_frames++;

  // Wake on arrival within 1.2 m after a gap: no baseline/drop needed when
  // the empty scene is beyond sensor range (the common desk case). Wake at
  // sample time through the presence module's own entry point - waiting for
  // presenceTick's next 250 ms evaluation would add up to a quarter second.
  if (!s_present && freshAfterGap && raw <= kWakeMaxMm) {
    // Restart delayed-off so presenceTick sees the arrival (night-wake hold).
    s_condSinceMs = now;
    setPresent(true, now);
    deckPresenceWake();
    return;
  }

  // Fast stream: median of window 3, then reject jumps >250 mm vs previous
  // accepted value (skip that sample); reject fast readings <3 cm as phantom.
  pushSample(s_fast, s_fastCount, kFastWindow, raw);
  const uint16_t med = medianCopy(s_fast, s_fastCount);
  const int32_t prev = s_prevAcceptedMm;
  const bool jump = prev >= 0 &&
                    ((int32_t)med - prev > (int32_t)kJumpMm || prev - (int32_t)med > (int32_t)kJumpMm);
  if (!jump && med >= kFastMinMm) {
    s_prevAcceptedMm = med;

    // Presence on drop = baseline - fast (cm), hysteresis + condition timing.
    const float dropCm = baselineMm() / 10.0f - (float)med / 10.0f;
    const bool wasCond = s_cond;
    // Hysteresis reference: once on, stay on until drop <kOffCm; off needs >=kOnCm.
    if (s_cond || s_present) s_cond = dropCm >= kOffCm;
    else s_cond = dropCm >= kOnCm;
    if (s_cond != wasCond) s_condSinceMs = now;

    // Inactivity: distance moved >=10 mm counts as activity.
    int32_t move = (int32_t)med - (int32_t)s_activityDistMm;
    if (move < 0) move = -move;
    if (!s_activitySet || move >= (int32_t)kMoveMm) {
      s_lastActivityMs = now;
      s_activityDistMm = med;
      s_activitySet = true;
    }
  }

  // Baseline over raw samples, frozen while present.
  if (!s_present) {
    pushSample(s_base, s_baseCount, kBaselineWindow, raw);
    s_baselineMm = (float)medianCopy(s_base, s_baseCount);
    s_lastGoodBaselineMm = s_baselineMm;
  }
}

void startSensor() {
  const uint8_t sda = tofSettings.sdaPin;
  const uint8_t scl = tofSettings.sclPin;
  if (sda == 0 || scl == 0 || sda == scl) {
    Serial.println("ToF: SDA/SCL pins not chosen, staying disabled");
    return;
  }
  if (!ledPinAllowed(sda) || !ledPinAllowed(scl)) {
    Serial.printf("ToF: GPIO %u/%u not allowed on this board, staying disabled\n",
                  (unsigned)sda, (unsigned)scl);
    return;
  }
  Wire1.begin(sda, scl, kI2cFreqHz);
  Wire1.setTimeOut(kI2cTimeoutMs);  // bounded; never hang on a missing sensor
  s_sensor.setBus(&Wire1);
  // Probe the sensor at 0x29; init checks the model ID register.
  if (!s_sensor.init()) {
    Serial.printf("ToF: no VL53L0X at 0x%02X on GPIO %u/%u, staying disabled\n",
                  kTofAddr, (unsigned)sda, (unsigned)scl);
    Wire1.end();
    return;
  }
  s_sensor.setMeasurementTimingBudget(kTimingBudgetUs);  // ~15 Hz free-run
  s_sensor.startContinuous();                            // back-to-back mode
  s_active = true;
  Serial.printf("ToF: VL53L0X on GPIO %u/%u, 120 ms budget, continuous\n",
                (unsigned)sda, (unsigned)scl);
}

}  // namespace

void tofBegin() { applyTofSettings(); }

void applyTofSettings() {
  // Stop old sensor/bus if it was on.
  if (s_active) {
    s_sensor.stopContinuous();
    Wire1.end();
  }
  s_active = false;
  resetState();
  // No I2C traffic, no sensor init while disabled.
  if (!tofSettings.enabled) return;
  startSensor();
}

void tofTick() {
  if (!tofSettings.enabled || !s_active) return;  // one boolean check when disabled
  const uint32_t now = millis();

  // Screen touch counts as activity for inactivity.
  const uint32_t touch = deck::touchLastActivity();
  if (touch != s_lastTouchSeenMs) {
    s_lastTouchSeenMs = touch;
    if (s_present) s_lastActivityMs = now;
  }

  // Staleness: no valid frame for >900 ms => not present.
  if (s_haveValid && now - s_lastValidMs > kStaleMs) {
    s_haveValid = false;
    s_present = false;
    s_cond = false;
    s_condSinceMs = now;
    s_streak = 0;
    s_prevAcceptedMm = -1;
    s_fastCount = 0;
  }

  if (now - s_pollMs >= kPollMs) {
    s_pollMs = now;
    if (tofDataReady()) processSample(now);
  }
  updatePresence(now);
}

bool tofPresent() { return s_present; }

float tofDistanceCm() {
  return s_prevAcceptedMm >= 0 ? (float)s_prevAcceptedMm / 10.0f : -1.0f;
}

float tofBaselineCm() {
  const float b = baselineMm();
  return b > 0.0f ? b / 10.0f : -1.0f;
}

uint32_t tofFrameCount() { return s_frames; }
