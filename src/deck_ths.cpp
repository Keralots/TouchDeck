// Optional DHT22/DHT11 temperature + humidity sensor; see deck_ths.h.
#include "deck_ths.h"

#include <DHT.h>

#include "led.h"       // ledPinAllowed()
#include "settings.h"  // tempHumSettings

namespace {

constexpr uint32_t kReadMs = 30000;  // read at most every 30 s (DHT22 minimum interval is 2 s)
constexpr int kFailLimit = 4;        // this many failed reads in a row (~2 min) make the readings stale

DHT* s_dht = nullptr;    // allocated in thsBegin(), only when enabled + pin valid
bool s_ready = false;    // first successful read since thsBegin()
uint32_t s_lastReadMs = 0;
float s_tempC = NAN;     // last good values, kept while the readings are not stale
float s_hum = NAN;
int s_failStreak = 0;    // failed reads in a row since the last good one

}  // namespace

void thsBegin() {
  delete s_dht;  // stop/restart safe
  s_dht = nullptr;
  s_ready = false;
  s_failStreak = 0;
  s_lastReadMs = 0;
  if (!tempHumSettings.enabled) return;  // disabled: no pin touched
  if (tempHumSettings.pin == 0 || !ledPinAllowed(tempHumSettings.pin)) {
    Serial.printf("THS: GPIO %u not allowed on this board, staying disabled\n",
                  (unsigned)tempHumSettings.pin);
    return;
  }
  const uint8_t type = tempHumSettings.model == 1 ? DHT11 : DHT22;  // 0 = DHT22/AM2302, 1 = DHT11
  s_dht = new DHT(tempHumSettings.pin, type);
  s_dht->begin();
  Serial.printf("THS: %s on GPIO %u initialized\n", tempHumSettings.model == 1 ? "DHT11" : "DHT22",
                (unsigned)tempHumSettings.pin);
}

void thsTick() {
  if (!s_dht) return;  // disabled or pin refused: no reads
  const uint32_t now = millis();
  if (s_lastReadMs && (uint32_t)(now - s_lastReadMs) < kReadMs) return;
  s_lastReadMs = now;
  const float hum = s_dht->readHumidity();
  const float tempC = s_dht->readTemperature();  // Celsius
  if (isnan(tempC) || isnan(hum)) {
    s_failStreak++;
    return;  // keep last good values until the streak makes them stale
  }
  s_tempC = tempC;
  s_hum = hum;
  s_ready = true;
  s_failStreak = 0;
}

bool thsReady() { return s_ready; }

bool thsStale() { return s_failStreak >= kFailLimit; }

float thsTempC() { return s_tempC; }

float thsHum() { return s_hum; }
