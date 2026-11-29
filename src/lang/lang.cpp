#include "lang.h"
#include <Preferences.h>

extern const LangPack LANG_EN, LANG_DE, LANG_PL;

// The portal lists them in this order. English first: it fills every gap.
static const LangPack* const kLangs[] = {&LANG_EN, &LANG_DE, &LANG_PL};

static const LangPack* s_lang = nullptr;
static const char* s_tab[L_COUNT];

static void fill(const LangPack& p) {
  for (size_t i = 0; i < p.count; i++)
    if (p.entries[i].key < L_COUNT && p.entries[i].text) s_tab[p.entries[i].key] = p.entries[i].text;
}

bool langSet(const char* code) {
  for (const LangPack* p : kLangs) {
    if (!code || strcmp(p->code, code)) continue;
    for (const char*& t : s_tab) t = "";
    fill(LANG_EN);
    if (p != &LANG_EN) fill(*p);
    s_lang = p;
    return true;
  }
  return false;
}

// The first text asked for, maybe a start-up screen before the deck loads its settings.
static void ensure() {
  if (s_lang) return;
  Preferences p;
  String code = "en";
  if (p.begin("deckui", true)) {
    code = p.getString("lang", "en");
    p.end();
  }
  if (!langSet(code.c_str())) langSet("en");
}

const char* langCode() {
  ensure();
  return s_lang->code;
}

size_t langCount() { return sizeof(kLangs) / sizeof(kLangs[0]); }
const LangPack& langAt(size_t i) { return *kLangs[i < langCount() ? i : 0]; }

const char* tx(LangKey k) {
  ensure();
  return k < L_COUNT ? s_tab[k] : "";
}

const char* langDayShort(int wday) { return wday >= 0 && wday <= 6 ? tx((LangKey)(L_DAY_SUN + wday)) : ""; }

void langFormatDate(char* out, size_t n, const struct tm& t, bool full) {
  if (!n) return;
  const int wd = constrain(t.tm_wday, 0, 6), mo = constrain(t.tm_mon, 0, 11);
  size_t o = 0;
  auto put = [&](const char* s) {
    while (*s && o + 1 < n) out[o++] = *s++;
  };
  for (const char* p = tx(full ? L_DATE_LONG : L_DATE_SHORT); *p && o + 1 < n; p++) {
    if (*p != '%' || !p[1]) {
      out[o++] = *p;
      continue;
    }
    char num[4];
    switch (*++p) {
      case 'a': put(tx((LangKey)(L_DAY_SUN + wd))); break;
      case 'A': put(tx((LangKey)(L_DAYL_SUN + wd))); break;
      case 'b': put(tx((LangKey)(L_MON_JAN + mo))); break;
      case 'B': put(tx((LangKey)(L_MONL_JAN + mo))); break;
      case 'd':
        snprintf(num, sizeof(num), "%d", t.tm_mday);
        put(num);
        break;
      default: out[o++] = *p;
    }
  }
  out[o] = 0;
}

const char* langState(const char* state) {
  static const struct {
    const char* state;
    LangKey key;
  } kStates[] = {
    {"on", L_ON}, {"off", L_OFF}, {"open", L_OPEN}, {"closed", L_CLOSED}, {"opening", L_OPENING},
    {"closing", L_CLOSING}, {"locked", L_LOCKED}, {"unlocked", L_UNLOCKED}, {"playing", L_PLAYING},
    {"paused", L_PAUSED}, {"idle", L_IDLE}, {"home", L_HOME}, {"not_home", L_AWAY},
    {"unavailable", L_UNAVAILABLE}, {"unknown", L_UNKNOWN},
    {"heat", L_CL_HEAT}, {"cool", L_CL_COOL}, {"heat_cool", L_CL_HEAT_COOL}, {"auto", L_CL_AUTO},
    {"dry", L_CL_DRY}, {"fan_only", L_CL_FAN_ONLY}, {"heating", L_CL_HEATING}, {"cooling", L_CL_COOLING},
    {"drying", L_CL_DRYING}, {"fan", L_CL_FAN}, {"preheating", L_CL_PREHEATING}, {"defrosting", L_CL_DEFROSTING},
  };
  if (!state) return nullptr;
  for (const auto& s : kStates)
    if (!strcmp(state, s.state)) return tx(s.key);
  return nullptr;
}

bool langAscii(const char* text) {
  for (; text && *text; text++)
    if ((uint8_t)*text >= 0x80) return false;
  return true;
}
