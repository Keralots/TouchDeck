// Languages of the words the deck draws itself: dates, weather, tile states.
// Adding one: see src/lang/README.md.
#pragma once
#include <Arduino.h>
#include <time.h>

// Keep the order: every pack lists its words in it.
enum LangWord : uint8_t {
  W_ON, W_OFF, W_OPEN, W_CLOSED, W_OPENING, W_CLOSING, W_LOCKED, W_UNLOCKED,
  W_PLAYING, W_PAUSED, W_IDLE, W_HOME, W_AWAY, W_UNAVAILABLE,
  W_SCENE, W_SCRIPT, W_RUNNING, W_PRESS,
  W_FEELS, W_HUMIDITY, W_WIND, W_SET_PLACE, W_NO_DATA,
  W_COUNT
};

// Weather conditions, as Open-Meteo's WMO codes group them (deck_weather.cpp).
enum LangWeather : uint8_t {
  WT_CLEAR, WT_MOSTLY_CLEAR, WT_PARTLY_CLOUDY, WT_OVERCAST, WT_FOG,
  WT_DRIZZLE, WT_FREEZING_DRIZZLE, WT_LIGHT_RAIN, WT_RAIN, WT_HEAVY_RAIN, WT_FREEZING_RAIN,
  WT_LIGHT_SNOW, WT_SNOW, WT_HEAVY_SNOW, WT_SNOW_GRAINS, WT_SHOWERS, WT_SNOW_SHOWERS,
  WT_THUNDERSTORM, WT_HAIL_STORM,
  WT_COUNT
};

// A missing (nullptr) entry falls back to English.
struct LangPack {
  const char* code;  // ISO 639-1, kept in the settings
  const char* name;  // in its own language, for the portal
  const char* daysShort[7];    // Sunday first
  const char* daysLong[7];
  const char* monthsShort[12];
  const char* monthsLong[12];  // as written inside a date
  // %a %A day, %b %B month, %d day of the month, %% a percent sign
  const char* dateShort;
  const char* dateLong;
  const char* words[W_COUNT];
  const char* weather[WT_COUNT];
};

bool langSet(const char* code);  // false: unknown, nothing changed
const char* langCode();
size_t langCount();
const LangPack& langAt(size_t i);

const char* langWord(LangWord w);
const char* langWeather(LangWeather w);
const char* langDayShort(int wday);
// A date in the language's order: full = the long day and month names.
void langFormatDate(char* out, size_t n, const struct tm& t, bool full);
// A Home Assistant state as a word ("on" -> "On"), nullptr when it has none.
const char* langState(const String& state);
