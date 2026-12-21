#include "deck_weather.h"
#include "deck_art.h"
#include "deck_ha.h"
#include "lang/lang.h"
#include "psram_json.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <algorithm>

namespace deck {

namespace {

constexpr uint32_t FETCH_MS = 15UL * 60UL * 1000UL;
constexpr uint32_t HA_FETCH_MS = 10UL * 60UL * 1000UL;
constexpr uint32_t RETRY_MS = 60UL * 1000UL;
constexpr uint32_t BOOT_WAIT_MS = 8000;  // let Home Assistant and the pages come up first
constexpr time_t CLOCK_SET = 1609459200;  // 2021-01-01: before this the clock is not set

portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
WeatherData s_data = {};
char s_error[96] = "";
bool s_wanted = false, s_imperial = false;
float s_lat = 0, s_lon = 0;
char s_entity[HA_RAW_ID] = "";  // "" = Open-Meteo
// Bumps on every change of place, units or source: a fetch started before it is thrown away.
uint32_t s_gen = 0;
// s_busy is set by the loop before the task starts and cleared by the task last.
volatile bool s_busy = false;
bool s_kick = false;
uint32_t s_waitFrom = 0, s_wait = BOOT_WAIT_MS;
volatile bool s_ok = false;
// The task's stack is in PSRAM: the loop deletes it once it has parked itself.
TaskHandle_t s_task = nullptr;

struct Job {
  uint32_t gen;
  float lat, lon;
  bool imperial;
  char entity[HA_RAW_ID];
};

void setError(const char* text) {
  portENTER_CRITICAL(&s_mux);
  strlcpy(s_error, text, sizeof(s_error));
  portEXIT_CRITICAL(&s_mux);
}

// "HH:MM" out of "2026-07-03T04:30".
void clockOf(const char* iso, char out[6]) {
  out[0] = '\0';
  const char* t = iso ? strchr(iso, 'T') : nullptr;
  if (t && strlen(t) >= 6) {
    memcpy(out, t + 1, 5);
    out[5] = '\0';
  }
}

int8_t weekdayOf(const char* iso) {
  int y, m, d;
  if (!iso || sscanf(iso, "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12) return -1;
  static const int T[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y--;
  return (int8_t)((y + y / 4 - y / 100 + y / 400 + T[m - 1] + d) % 7);
}

bool fetchOpenMeteo(const Job& j, WeatherData& w, char* err, size_t en) {
  char url[520];
  // Plain HTTP: a public forecast, and no TLS handshake beside the UI.
  const int len = snprintf(
      url, sizeof(url),
      "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
      "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,weather_code,wind_speed_10m"
      "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset"
      "&hourly=temperature_2m,precipitation_probability,weather_code,is_day"
      "&forecast_hours=%d&timezone=auto&forecast_days=%d%s",
      j.lat, j.lon, WEATHER_HOURS, WEATHER_DAYS, j.imperial ? "&temperature_unit=fahrenheit&wind_speed_unit=mph" : "");
  if (len < 0 || len >= (int)sizeof(url)) {
    strlcpy(err, "Weather: bad place", en);
    return false;
  }

  WiFiClient client;
  HTTPClient http;
  http.setTimeout(10000);
  http.useHTTP10(true);
  if (!http.begin(client, url)) {
    strlcpy(err, "Weather: no connection", en);
    return false;
  }
  const int code = http.GET();
  if (code != HTTP_CODE_OK) {
    http.end();
    if (code < 0) snprintf(err, en, "Weather service unreachable (%d)", code);
    else snprintf(err, en, "Weather service HTTP %d", code);
    return false;
  }
  JsonDocument doc(psramJson());
  const DeserializationError e = deserializeJson(doc, http.getStream());
  http.end();
  JsonObjectConst current = doc["current"], daily = doc["daily"], hourly = doc["hourly"];
  if (e || current.isNull() || daily.isNull()) {
    strlcpy(err, "Weather: unreadable reply", en);
    return false;
  }

  w.temp = current["temperature_2m"] | 0.0f;
  w.feels = current["apparent_temperature"] | w.temp;
  w.wind = current["wind_speed_10m"] | 0.0f;
  w.humidity = (uint8_t)constrain((int)(current["relative_humidity_2m"] | 0), 0, 100);
  w.code = (uint8_t)(current["weather_code"] | 3);
  w.day = (current["is_day"] | 1) != 0;
  clockOf(daily["sunrise"][0], w.sunrise);
  clockOf(daily["sunset"][0], w.sunset);
  for (int i = 0; i < WEATHER_DAYS; i++) {
    if (daily["temperature_2m_max"][i].isNull()) break;
    WeatherDay& d = w.days[w.nDays++];
    d.wday = weekdayOf(daily["time"][i]);
    d.code = (uint8_t)(daily["weather_code"][i] | 3);
    d.hi = daily["temperature_2m_max"][i] | 0.0f;
    d.lo = daily["temperature_2m_min"][i] | 0.0f;
    d.rain = (int8_t)constrain((int)(daily["precipitation_probability_max"][i] | -1), -1, 100);
  }
  for (int i = 0; i < WEATHER_HOURS; i++) {
    if (hourly["temperature_2m"][i].isNull()) break;
    WeatherHour& h = w.hours[w.nHours++];
    char hm[6];
    clockOf(hourly["time"][i], hm);
    h.hour = (int8_t)atoi(hm);
    h.code = (uint8_t)(hourly["weather_code"][i] | 3);
    h.day = (hourly["is_day"][i] | 1) != 0;
    h.temp = hourly["temperature_2m"][i] | 0.0f;
    h.rain = (int8_t)constrain((int)(hourly["precipitation_probability"][i] | -1), -1, 100);
  }
  return true;
}

// --- Home Assistant weather entity: its state now, then weather.get_forecasts over REST
// (the WebSocket library drops frames over 15 KB, an hourly forecast can be bigger).

uint8_t haCode(const char* c) {
  static const struct {
    const char* name;
    uint8_t code;
  } kMap[] = {{"sunny", 0},          {"clear-night", 0},     {"partlycloudy", 2},     {"cloudy", 3},
              {"fog", 45},           {"rainy", 63},          {"pouring", 65},         {"snowy", 73},
              {"snowy-rainy", WX_SLEET}, {"hail", WX_HAIL},  {"lightning", 95},       {"lightning-rainy", 95},
              {"windy", WX_WINDY},   {"windy-variant", WX_WINDY_CLOUDY}, {"exceptional", WX_EXCEPTIONAL}};
  if (c)
    for (const auto& m : kMap)
      if (!strcmp(c, m.name)) return m.code;
  return WX_UNKNOWN;
}

// Temperatures in the deck's units: HA gives the entity's own (C, F or K).
float haTemp(float v, const char* unit, bool toF) {
  float c = v;
  if (strchr(unit, 'F')) c = (v - 32) * 5 / 9;
  else if (!strcmp(unit, "K")) c = v - 273.15f;
  return toF ? c * 9 / 5 + 32 : c;
}

// km/h or mph; NAN for units the deck does not show (Beaufort).
float haWind(float v, const char* unit, bool mph) {
  float kmh;
  if (!strcmp(unit, "km/h")) kmh = v;
  else if (!strcmp(unit, "m/s")) kmh = v * 3.6f;
  else if (!strcmp(unit, "mph")) kmh = v * 1.609344f;
  else if (!strcmp(unit, "kn")) kmh = v * 1.852f;
  else if (!strcmp(unit, "ft/s")) kmh = v * 1.09728f;
  else return NAN;
  return mph ? kmh / 1.609344f : kmh;
}

bool sunUp(const Job& j, time_t t) {
  const ArtTime at = {(uint32_t)t, j.lat != 0 || j.lon != 0, j.lat, j.lon};
  return artSunHeight(at) > -0.833f;  // the sun's upper edge above the horizon, as the wallpapers
}

// One REST call, its reply parsed through filter into doc.
bool haJson(const char* path, const char* body, JsonDocument& filter, JsonDocument& doc, char* err, size_t en) {
  HTTPClient http;
  String why;
  if (!haOpenRest(http, path, why)) {
    snprintf(err, en, "Weather: %s", why.c_str());
    return false;
  }
  int code;
  if (body) {
    http.addHeader("Content-Type", "application/json");
    code = http.POST(String(body));
  } else {
    code = http.GET();
  }
  if (code != HTTP_CODE_OK) {
    http.end();
    if (code == 404) snprintf(err, en, "Weather: Home Assistant has no %s", path);
    else if (code < 0) snprintf(err, en, "Weather: Home Assistant unreachable (%d)", code);
    else snprintf(err, en, "Weather: Home Assistant HTTP %d", code);
    return false;
  }
  const DeserializationError e = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (e) {
    strlcpy(err, "Weather: unreadable Home Assistant reply", en);
    return false;
  }
  return true;
}

// The forecast array of a get_forecasts reply; null when the reply has none.
JsonArrayConst haForecast(const Job& j, const char* type, JsonDocument& doc, char* err, size_t en) {
  char body[HA_RAW_ID + 48];
  snprintf(body, sizeof(body), "{\"entity_id\":\"%s\",\"type\":\"%s\"}", j.entity, type);
  // A pointer, not the array: ArduinoJson takes a char array for a literal of its full size.
  const char* id = j.entity;
  JsonDocument filter;
  JsonObject f = filter["service_response"][id]["forecast"][0].to<JsonObject>();
  for (const char* k : {"datetime", "condition", "temperature", "templow", "precipitation_probability", "is_daytime"})
    f[k] = true;
  if (!haJson("/api/services/weather/get_forecasts?return_response", body, filter, doc, err, en)) return {};
  JsonArrayConst a = doc["service_response"][id]["forecast"];
  if (a.isNull()) snprintf(err, en, "Weather: no %s forecast from %s", type, j.entity);
  return a;
}

int8_t haRain(JsonVariantConst v) {
  return v.is<float>() ? (int8_t)constrain((int)lroundf(v.as<float>()), 0, 100) : -1;
}

bool fetchHaCalls(const Job& j, WeatherData& w, char* err, size_t en) {
  const time_t now = time(nullptr);
  char path[HA_RAW_ID + 16];
  snprintf(path, sizeof(path), "/api/states/%s", j.entity);
  JsonDocument filter, doc(psramJson());
  filter["state"] = true;
  for (const char* k : {"temperature", "apparent_temperature", "humidity", "wind_speed", "temperature_unit",
                        "wind_speed_unit", "supported_features"})
    filter["attributes"][k] = true;
  if (!haJson(path, nullptr, filter, doc, err, en)) return false;
  JsonObjectConst a = doc["attributes"];
  const char* state = doc["state"] | "";
  if (!a["temperature"].is<float>() || !strcmp(state, "unavailable") || !strcmp(state, "unknown")) {
    snprintf(err, en, "Weather: %s is %s", j.entity, *state ? state : "empty");
    return false;
  }
  char tu[8], wu[8];
  strlcpy(tu, a["temperature_unit"] | "", sizeof(tu));
  strlcpy(wu, a["wind_speed_unit"] | "", sizeof(wu));
  const uint32_t features = a["supported_features"] | 0;
  w.temp = haTemp(a["temperature"].as<float>(), tu, j.imperial);
  w.feels = a["apparent_temperature"].is<float>() ? haTemp(a["apparent_temperature"].as<float>(), tu, j.imperial) : NAN;
  w.humidity = a["humidity"].is<float>() ? (uint8_t)constrain((int)lroundf(a["humidity"].as<float>()), 0, 100) : 255;
  w.wind = a["wind_speed"].is<float>() ? haWind(a["wind_speed"].as<float>(), wu, j.imperial) : NAN;
  w.code = haCode(state);
  w.day = strcmp(state, "clear-night") && sunUp(j, now);

  struct tm today;
  localtime_r(&now, &today);
  float todayHi = w.temp, todayLo = w.temp;  // today's range from its hours when the days start tomorrow

  if (features & 2) {  // WeatherEntityFeature.FORECAST_HOURLY
    JsonArrayConst hours = haForecast(j, "hourly", doc, err, en);
    if (hours.isNull()) return false;
    for (JsonObjectConst h : hours) {
      time_t t;
      if (!haParseTime(h["datetime"].as<const char*>(), t) || t + 3600 <= now || !h["temperature"].is<float>()) continue;
      struct tm lt;
      localtime_r(&t, &lt);
      const float temp = haTemp(h["temperature"].as<float>(), tu, j.imperial);
      if (lt.tm_yday == today.tm_yday && lt.tm_year == today.tm_year) {  // all of today, past the shown hours
        todayHi = std::max(todayHi, temp);
        todayLo = std::min(todayLo, temp);
      }
      if (w.nHours >= WEATHER_HOURS) continue;
      const char* c = h["condition"] | "";
      if (!w.nHours && t > now) {  // the list starts at the next hour: the hour now comes first
        WeatherHour& n = w.hours[w.nHours++];
        n = {(int8_t)today.tm_hour, w.code, w.day, w.temp, -1};
      }
      WeatherHour& o = w.hours[w.nHours++];
      o.hour = (int8_t)lt.tm_hour;
      o.code = haCode(c);
      o.day = h["is_daytime"].is<bool>() ? h["is_daytime"].as<bool>() : sunUp(j, t);
      if (!strcmp(c, "clear-night")) o.day = false;
      o.temp = temp;
      o.rain = haRain(h["precipitation_probability"]);
    }
  }
  if (features & 1) {  // WeatherEntityFeature.FORECAST_DAILY
    JsonArrayConst days = haForecast(j, "daily", doc, err, en);
    if (days.isNull()) return false;
    for (JsonObjectConst d : days) {
      time_t t;
      if (w.nDays >= WEATHER_DAYS) break;
      if (!haParseTime(d["datetime"].as<const char*>(), t) || !d["temperature"].is<float>()) continue;
      struct tm lt;
      localtime_r(&t, &lt);
      const bool isToday = lt.tm_yday == today.tm_yday && lt.tm_year == today.tm_year;
      if (!isToday && t < now) continue;  // a day before today
      if (!w.nDays && !isToday) {  // the list starts tomorrow: today first, from now and its hours
        WeatherDay& n = w.days[w.nDays++];
        n = {(int8_t)today.tm_wday, w.code, todayHi, todayLo, -1};
        if (w.nDays >= WEATHER_DAYS) break;
      }
      WeatherDay& o = w.days[w.nDays++];
      o.wday = (int8_t)lt.tm_wday;
      o.code = haCode(d["condition"] | "");
      o.hi = haTemp(d["temperature"].as<float>(), tu, j.imperial);
      // Without a low from the integration the day's bar shrinks to its high.
      o.lo = d["templow"].is<float>() ? haTemp(d["templow"].as<float>(), tu, j.imperial) : o.hi;
      o.rain = haRain(d["precipitation_probability"]);
    }
  }
  return true;
}

// Now and the forecasts all from one Home Assistant: a change of its address or token
// during the calls throws the result away.
bool fetchHa(const Job& j, WeatherData& w, char* err, size_t en) {
  const uint32_t cred = haCredGeneration();
  const bool ok = fetchHaCalls(j, w, err, en);
  if (ok && cred != haCredGeneration()) {
    strlcpy(err, "Weather: Home Assistant settings changed", en);
    return false;
  }
  return ok;
}

void task(void*) {
  Job j;
  portENTER_CRITICAL(&s_mux);
  j.gen = s_gen;
  j.lat = s_lat;
  j.lon = s_lon;
  j.imperial = s_imperial;
  memcpy(j.entity, s_entity, sizeof(j.entity));
  portEXIT_CRITICAL(&s_mux);
  WeatherData w = {};
  char err[128] = "";  // s_error keeps the first 95 chars
  const bool ok = j.entity[0] ? fetchHa(j, w, err, sizeof(err)) : fetchOpenMeteo(j, w, err, sizeof(err));
  w.valid = true;
  w.fetchedMs = millis();
  portENTER_CRITICAL(&s_mux);
  if (j.gen == s_gen) {
    if (ok) {
      w.serial = s_data.serial + 1;
      s_data = w;
      s_error[0] = '\0';
    } else {
      strlcpy(s_error, err, sizeof(s_error));
    }
  }
  portEXIT_CRITICAL(&s_mux);
  if (ok) Serial.printf("Weather: %.1f, code %d, %d days, %d hours%s\n", w.temp, w.code, w.nDays, w.nHours,
                        j.entity[0] ? " (Home Assistant)" : "");
  else Serial.printf("%s\n", err);
  s_ok = ok;
  s_busy = false;
  vTaskSuspend(nullptr);
}

}  // namespace

void weatherConfigure(bool wanted, float lat, float lon, bool imperial, const char* entity) {
  if (!entity) entity = "";
  const bool changed = lat != s_lat || lon != s_lon || imperial != s_imperial || strcmp(entity, s_entity);
  portENTER_CRITICAL(&s_mux);
  s_lat = lat;
  s_lon = lon;
  s_imperial = imperial;
  strlcpy(s_entity, entity, sizeof(s_entity));
  if (changed) {
    const uint32_t serial = s_data.serial + 1;
    s_data = {};
    s_data.serial = serial;
    s_error[0] = '\0';
    s_gen++;
  }
  portEXIT_CRITICAL(&s_mux);
  if (changed || (wanted && !s_wanted)) s_kick = true;
  s_wanted = wanted;
}

// 0,0 (open sea) is "not set".
bool weatherPlaceSet() { return s_lat != 0 || s_lon != 0; }

bool weatherFromHa() { return s_entity[0] != '\0'; }

void weatherEntity(char* out, size_t n) {
  portENTER_CRITICAL(&s_mux);
  strlcpy(out, s_entity, n);
  portEXIT_CRITICAL(&s_mux);
}

bool weatherPlace(float& lat, float& lon) {
  portENTER_CRITICAL(&s_mux);
  lat = s_lat;
  lon = s_lon;
  portEXIT_CRITICAL(&s_mux);
  return lat != 0 || lon != 0;
}

void weatherTick() {
  const uint32_t now = millis();
  if (s_task) {
    if (s_busy || eTaskGetState(s_task) != eSuspended) return;
    vTaskDeleteWithCaps(s_task);
    s_task = nullptr;
    s_waitFrom = now;
    s_wait = s_ok ? (weatherFromHa() ? HA_FETCH_MS : FETCH_MS) : RETRY_MS;
  }
  if (s_kick && now >= BOOT_WAIT_MS) {
    s_kick = false;
    s_wait = 0;
  }
  if (now - s_waitFrom < s_wait) return;
  const bool ha = weatherFromHa();
  if (!s_wanted || (!ha && !weatherPlaceSet()) || WiFi.status() != WL_CONNECTED) {
    s_waitFrom = now;
    s_wait = 5000;
    return;
  }
  // Home Assistant: only while its link is up (it drops on purpose for the daily download),
  // and with the clock set, which the forecast's hours and days are sorted by.
  if (ha && (haLink() != HA_CONNECTED || time(nullptr) < CLOCK_SET)) {
    setError(haLink() != HA_CONNECTED ? "Weather: waiting for Home Assistant" : "Weather: waiting for the clock");
    s_waitFrom = now;
    s_wait = 5000;
    return;
  }
  s_busy = true;
  if (xTaskCreatePinnedToCoreWithCaps(task, "deck_weather", 8192, nullptr, 1, &s_task, 0, MALLOC_CAP_SPIRAM) != pdPASS) {
    s_task = nullptr;
    s_busy = false;
    s_waitFrom = now;
    s_wait = RETRY_MS;
    setError("Weather: not enough memory");
  }
}

uint32_t weatherSerial() { return s_data.serial; }

void weatherGet(WeatherData& out) {
  portENTER_CRITICAL(&s_mux);
  out = s_data;
  portEXIT_CRITICAL(&s_mux);
}

void weatherError(char* out, size_t n) {
  portENTER_CRITICAL(&s_mux);
  strlcpy(out, s_error, n);
  portEXIT_CRITICAL(&s_mux);
}

bool weatherPreview(int code, bool day) {
  static const uint8_t kinds[] = {0, 2, 3, 45, 63, 73, 95};
  portENTER_CRITICAL(&s_mux);
  const bool ok = s_data.valid;
  if (ok) {
    s_data.code = (uint8_t)code;
    s_data.day = day;
    for (int i = 1; i < s_data.nDays; i++) s_data.days[i].code = kinds[(i - 1) % 7];
    for (int i = 1; i < s_data.nHours; i++) {
      s_data.hours[i].code = kinds[(i - 1) % 7];
      s_data.hours[i].day = day;
    }
    s_data.serial++;
  }
  portEXIT_CRITICAL(&s_mux);
  return ok;
}

WeatherKind weatherKind(int code) {
  switch (code) {  // the deck's own codes for Home Assistant conditions
    case WX_SLEET: return WX_SNOW;
    case WX_HAIL: return WX_RAIN;
    case WX_WINDY: return WX_PARTLY;
    case WX_WINDY_CLOUDY: case WX_EXCEPTIONAL: case WX_UNKNOWN: return WX_CLOUD;
  }
  if (code == 0) return WX_CLEAR;
  if (code <= 2) return WX_PARTLY;
  if (code == 3) return WX_CLOUD;
  if (code == 45 || code == 48) return WX_FOG;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return WX_SNOW;
  if (code >= 95) return WX_STORM;
  return WX_RAIN;  // the 5x / 6x / 8x drizzle, rain and showers
}

// WMO code 4677 as Open-Meteo reports it, and the deck's own codes above 199.
const char* weatherText(int code) {
  switch (code) {
    case 0: return tx(L_WX_CLEAR);
    case 1: return tx(L_WX_MOSTLY_CLEAR);
    case 2: return tx(L_WX_PARTLY_CLOUDY);
    case 3: return tx(L_WX_OVERCAST);
    case 45: case 48: return tx(L_WX_FOG);
    case 51: case 53: case 55: return tx(L_WX_DRIZZLE);
    case 56: case 57: return tx(L_WX_FREEZING_DRIZZLE);
    case 61: return tx(L_WX_LIGHT_RAIN);
    case 63: return tx(L_WX_RAIN);
    case 65: return tx(L_WX_HEAVY_RAIN);
    case 66: case 67: return tx(L_WX_FREEZING_RAIN);
    case 71: return tx(L_WX_LIGHT_SNOW);
    case 73: return tx(L_WX_SNOW);
    case 75: return tx(L_WX_HEAVY_SNOW);
    case 77: return tx(L_WX_SNOW_GRAINS);
    case 80: case 81: case 82: return tx(L_WX_SHOWERS);
    case 85: case 86: return tx(L_WX_SNOW_SHOWERS);
    case 95: return tx(L_WX_THUNDERSTORM);
    case 96: case 99: return tx(L_WX_HAIL_STORM);
    case WX_SLEET: return tx(L_WX_SLEET);
    case WX_HAIL: return tx(L_WX_HAIL);
    case WX_WINDY: case WX_WINDY_CLOUDY: return tx(L_WX_WINDY);
    case WX_EXCEPTIONAL: return tx(L_WX_EXCEPTIONAL);
    default: return "";
  }
}

}  // namespace deck
