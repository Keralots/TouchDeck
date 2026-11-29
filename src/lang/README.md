# Languages on the screen

Everything the deck draws itself can be translated: dates, the weather tile, tile states such as On / Off,
the quick panel, cards, the clock card, the page editor on the device, rotary encoder popups, printer tiles and
print stages, short messages, and the WiFi setup and update screens. The web portal stays in English.

Names that come from Home Assistant, the printer or the PC (entity names, error descriptions published by Bambu
Lab, track titles) are shown as they arrive. So are printer connection errors such as "Invalid LAN credentials":
the portal shows the same text.

## Adding a language

1. Copy `lang_en.cpp` to `lang_<code>.cpp` (`<code>` = the ISO 639-1 code, for example `fr`).
2. Rename `kEn` and `LANG_EN`, and set the code and the language's own name in the `LANG_PACK(...)` line:
   `extern const LangPack LANG_FR = LANG_PACK("fr", "Français", kFr);`
3. Translate the texts. Each line is `{key, "text"}`, so the order does not matter. A line you leave out shows
   the English text, so a pack can grow step by step.
4. In `lang.cpp` add `LANG_<CODE>` to the `extern` line and to `kLangs`. The portal's Language list picks it up.
5. Run `python tools/lang_check.py <code>`: it lists keys the pack does not know, keys listed twice, and texts
   whose `%s` / `%d` / `%u` placeholders differ from English. It also prints the keys still shown in English.

Notes:

- Keep every `%s`, `%d`, `%u`, `%.1f`, `%.3g` of the English text, in the same order: the deck fills them in
  that order. The check above catches a mismatch, which could otherwise crash the deck.
- Dates: `L_DATE_SHORT` and `L_DATE_LONG` order them with `%a` / `%A` (short / long day), `%b` / `%B`
  (short / long month) and `%d` (day of the month). The short date sits on small tiles: keep it short.
  `L_MONL_*` is the month as written inside a date (Polish "29 listopada", not "listopad").
- Tile states share a line with the icon, and buttons are narrow: short words fit best. A text that does not fit
  is cut with "..." or, on quick panel buttons, replaced by the symbol alone.
- The badge on a big printer tile (`L_PRN_B_*`) is written in capitals.
- The fonts hold Latin with accents (Unicode up to U+017F: German, Polish, French, Czech, ...). Other scripts
  (Cyrillic, Greek, CJK) need bigger fonts and are not supported yet.

## Adding a text to the firmware

Add a key to `enum LangKey` in `lang.h`, its English text to `lang_en.cpp`, and use `tx(L_KEY)` in the code.
Other packs show the English text until someone translates it.
