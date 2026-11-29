#include "lang.h"

extern const LangPack LANG_EN, LANG_DE, LANG_PL;

// The portal lists them in this order; English first, it is the fallback.
static const LangPack* const kLangs[] = {&LANG_EN, &LANG_DE, &LANG_PL};

static const LangPack* s_lang = &LANG_EN;

bool langSet(const char* code) {
  for (const LangPack* p : kLangs)
    if (code && !strcmp(p->code, code)) {
      s_lang = p;
      return true;
    }
  return false;
}

const char* langCode() { return s_lang->code; }
size_t langCount() { return sizeof(kLangs) / sizeof(kLangs[0]); }
const LangPack& langAt(size_t i) { return *kLangs[i < langCount() ? i : 0]; }

static const char* pick(const char* own, const char* en) { return own ? own : en; }

const char* langWord(LangWord w) {
  if (w >= W_COUNT) return "";
  return pick(s_lang->words[w], LANG_EN.words[w]);
}

const char* langWeather(LangWeather w) {
  if (w >= WT_COUNT) return "";
  return pick(s_lang->weather[w], LANG_EN.weather[w]);
}

const char* langDayShort(int wday) {
  if (wday < 0 || wday > 6) return "";
  return pick(s_lang->daysShort[wday], LANG_EN.daysShort[wday]);
}

void langFormatDate(char* out, size_t n, const struct tm& t, bool full) {
  if (!n) return;
  const LangPack& L = *s_lang;
  const char* fmt = full ? pick(L.dateLong, LANG_EN.dateLong) : pick(L.dateShort, LANG_EN.dateShort);
  const int wd = constrain(t.tm_wday, 0, 6), mo = constrain(t.tm_mon, 0, 11);
  size_t o = 0;
  auto put = [&](const char* s) {
    while (*s && o + 1 < n) out[o++] = *s++;
  };
  for (const char* p = fmt; *p && o + 1 < n; p++) {
    if (*p != '%' || !p[1]) {
      out[o++] = *p;
      continue;
    }
    char num[4];
    switch (*++p) {
      case 'a': put(pick(L.daysShort[wd], LANG_EN.daysShort[wd])); break;
      case 'A': put(pick(L.daysLong[wd], LANG_EN.daysLong[wd])); break;
      case 'b': put(pick(L.monthsShort[mo], LANG_EN.monthsShort[mo])); break;
      case 'B': put(pick(L.monthsLong[mo], LANG_EN.monthsLong[mo])); break;
      case 'd':
        snprintf(num, sizeof(num), "%d", t.tm_mday);
        put(num);
        break;
      default: out[o++] = *p;
    }
  }
  out[o] = 0;
}

const char* langState(const String& state) {
  static const struct {
    const char* state;
    LangWord word;
  } kStates[] = {
    {"on", W_ON}, {"off", W_OFF}, {"open", W_OPEN}, {"closed", W_CLOSED}, {"opening", W_OPENING},
    {"closing", W_CLOSING}, {"locked", W_LOCKED}, {"unlocked", W_UNLOCKED}, {"playing", W_PLAYING},
    {"paused", W_PAUSED}, {"idle", W_IDLE}, {"home", W_HOME}, {"not_home", W_AWAY},
  };
  for (const auto& s : kStates)
    if (state == s.state) return langWord(s.word);
  return nullptr;
}
