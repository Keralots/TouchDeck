# Languages on the screen

The deck draws a few words itself: dates (clock, photo frame, PC page, a print's end), the weather tile and its
forecast, and tile states such as On / Off. The portal, the page editor and the quick panel stay in English.

## Adding a language

1. Copy `lang_en.cpp` to `lang_<code>.cpp` (`<code>` = the ISO 639-1 code, for example `fr`).
2. Rename `LANG_EN` to `LANG_<CODE>`, set `.code` and `.name` (the language's own name, as the portal lists it).
3. Translate the strings. Keep every line and the order: each one carries the name of its slot in a comment,
   and a deleted line would shift all the words after it. For a word you cannot translate yet write `nullptr`;
   the deck then uses the English one.
4. In `lang.cpp` add `LANG_<CODE>` to the `extern` line and to `kLangs`. The portal's Language list picks it up.

Notes:

- `monthsLong` is the form used inside a date (Polish "29 listopada", not "listopad").
- `dateShort` / `dateLong` order the date: `%a` / `%A` short / long day, `%b` / `%B` short / long month,
  `%d` the day of the month. `dateShort` must stay short: it sits on small tiles.
- The fonts hold Latin with accents (Unicode up to U+017F: German, Polish, French, Czech, ...). Other scripts
  (Cyrillic, Greek, CJK) need bigger fonts and are not supported yet.
- Keep the words short: a tile state shares its line with the icon. Check the weather tile on a narrow tile.
