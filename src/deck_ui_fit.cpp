// Deck UI: fitting tile content to the tile size.
#include "deck_ui_int.h"

namespace deckui {

// --- Pages -----------------------------------------------------------------------------
lv_obj_t* makeRoot(int w, int h) {
  lv_obj_t* r = lv_obj_create(lv_screen_active());
  lv_obj_remove_style_all(r);
  lv_obj_set_size(r, w, h);
  lv_obj_set_style_bg_color(r, lv_color_hex(C_BG), 0);
  lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
  if (s_theme == THEME_GLASS && wallSharp()) lv_obj_set_style_bg_image_src(r, wallSharp(), 0);
  lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  return r;
}

// --- PC metric tiles ------------------------------------------------------------------
// Identity colours by metric id.
constexpr uint32_t kMetricPalette[8] = {0x3987E5, 0x00A35C, 0xD55181, 0xC98500,
                                        0x199E70, 0xD95926, 0x9085E9, 0xE66767};

uint32_t metricAccent(const TileDef& d) {
  return d.hasColor ? d.color : kMetricPalette[(d.metric - 1) % 8];
}

uint32_t metricChart(const TileDef& d) { return d.hasChartColor ? d.chartColor : metricAccent(d); }
uint32_t tileText(const TileDef& d) { return d.hasTextColor ? d.textColor : C_TEXT; }

bool setText(lv_obj_t* l, const char* text) {
  if (!strcmp(lv_label_get_text(l), text)) return false;
  lv_label_set_text(l, text);
  return true;
}

// --- Tile fitting -----------------------------------------------------------------------
// A tile picks its padding, icon chip and type sizes from its pixel size (grid,
// span, top bar), so small tiles shrink text instead of overlapping it. Runs
// again on every size change.
constexpr int WIDE_W = 150;      // content width that earns the larger fonts

int lineH(const lv_font_t* f) { return lv_font_get_line_height(f); }
int textH(const lv_font_t* f, int lines) { return lines * lineH(f) + (lines - 1) * NAME_LINE_SP; }

void showObj(lv_obj_t* o, bool on) {
  if (!o) return;
  if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

void setFont(lv_obj_t* o, const lv_font_t* f) {
  if (lv_obj_get_style_text_font(o, LV_PART_MAIN) != f) lv_obj_set_style_text_font(o, f, 0);
}

void fitName(lv_obj_t* name, const lv_font_t* f, int lines) {
  setFont(name, f);
  lv_obj_set_style_text_line_space(name, NAME_LINE_SP, 0);
  lv_obj_set_width(name, lv_pct(100));
  lv_obj_set_height(name, LV_SIZE_CONTENT);
  lv_obj_set_style_max_height(name, textH(f, lines), 0);
}

bool iconOff(const TileRt& r) { return r.def->icon == "none"; }

// A plain icon ("iconStyle": "plain") fills its box; one in a circle keeps a
// margin. Few sizes: each is a TinyTTF font holding a file open.
void fitChip(TileRt& r, int size, int px = 0) {
  lv_obj_set_size(r.chip, size, size);
  if (!px) px = r.def->iconPlain ? (size >= 28 ? 28 : size >= 20 ? 20 : 16) : size >= 28 ? 20 : 16;
  if (r.anim) {  // no glyph: each size would take one of the few font slots
    r.iconPx = px;
    animFit(r, px);
  } else if (px != r.iconPx) {
    r.iconPx = px;
    HaEntity e;
    const bool known = r.def->entity.length() && haGetEntity(r.def->entity, e);
    r.iconCp = showIcon(r.icon, *r.def, known ? &e : nullptr, r.on, px, 0);
  }
}

int textW(const char* text, const lv_font_t* f) {
  lv_point_t s;
  lv_text_get_size(&s, text, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return s.x;
}

// Lines of f that fit in h px, at most 3.
int linesIn(const lv_font_t* f, int h) {
  int n = 0;
  while (n < 3 && textH(f, n + 1) <= h) n++;
  return n;
}

// No word wider than the line (LVGL would break it mid-word) and the wrapped
// text within the lines.
bool nameFits(const char* text, const lv_font_t* f, int w, int lines) {
  char word[48];
  for (const char* p = text; *p;) {
    while (*p == ' ') p++;
    size_t n = 0;
    while (p[n] && p[n] != ' ') n++;
    if (n) {
      const size_t k = LV_MIN(n, sizeof(word) - 1);
      memcpy(word, p, k);
      word[k] = 0;
      if (textW(word, f) > w) return false;
    }
    p += n;
  }
  lv_point_t s;
  lv_text_get_size(&s, text, f, 0, NAME_LINE_SP, w, LV_TEXT_FLAG_NONE);
  return s.y <= textH(f, lines);
}

const char* tileNameText(const TileRt& r) {
  return r.nameText.length() ? r.nameText.c_str() : lv_label_get_text(r.name);
}

// A new name; a large tile refits whole, as its name may take another line count.
void setTileName(TileRt& r, const char* text) {
  r.nameText = text;
  lv_label_set_text(r.name, text);
  if (r.largeFit || r.def->hideState) {  // the name decides the layout
    r.fitW = 0;
    fitTile(r);
  } else {
    fitNameText(r);
  }
}

// The name font: the fitted one, or smaller until the name fits whole (12 px
// truncates). Up to three lines where the tile is tall enough.
void fitNameText(TileRt& r) {
  if (!r.nameFont) return;
  static const lv_font_t* const kSteps[] = {&deck_font_20, &deck_font_17, &deck_font_14, &deck_font_12};
  const char* text = tileNameText(r);
  const lv_font_t* f = r.nameFont;
  int lines = 1;
  bool from = false;
  for (const lv_font_t* s : kSteps) {
    from = from || s == r.nameFont;
    if (!from || (s == &deck_font_17 && s != r.nameFont)) continue;  // 17 px only as "nameSize"
    f = s;
    lines = LV_MAX(1, linesIn(s, r.nameArea));
    if (nameFits(text, s, r.nameW, lines)) break;
  }
  fitName(r.name, f, lines);
}

// "iconStyle": "large": the icon left of the name and the reading or state,
// where the tile has the height for it and the width for text beside it.
constexpr int LARGE_GAP = 8;
constexpr int LARGE_TEXT_MIN = 72;   // a 2-of-4 column tile on a 320 px wide screen leaves 78
constexpr int LARGE_TEXT_TALL = 80;  // button not wider than tall: below this the corner layout looks better (#25)

// The deck's large icon size in room px, 0 = no large icon. Above 48 it shrinks to the
// room; a glyph then goes back to 48, as every size takes a TinyTTF font slot.
static int largePx(const TileRt& r, int room) {
  const int want = s_cfg.largeIcon;
  if (room >= want) return want;
  if (room < LARGE_ICON) return 0;
  return r.anim ? room & ~1 : LARGE_ICON;
}

// A layout's name font f under "nameSize": on a tile with the large icon style the 20 px
// one becomes 17 px (medium) or null = not this layout (small).
static const lv_font_t* sizedName(const TileRt& r, const lv_font_t* f) {
  if (f != &deck_font_20 || !r.def->iconLarge) return f;
  return s_cfg.nameSize == NAME_SMALL ? nullptr : s_cfg.nameSize == NAME_MEDIUM ? &deck_font_17 : f;
}

static int largeRoom(const TileRt& r, int cw, int ch, int textMin = LARGE_TEXT_MIN) {
  if (!r.def->iconLarge || iconOff(r) || r.presetBtns[0]) return 0;
  return largePx(r, LV_MIN(ch, cw - LARGE_GAP - textMin));
}

// The name over the sub line (subH tall), centred as one block beside the icon.
static void placeLargeText(TileRt& r, int subH) {
  const int y = LV_MAX(0, (r.largeH - r.largeNameH - subH) / 2);
  lv_obj_set_size(r.sub, lv_pct(100), LV_MAX(subH, 1));
  lv_obj_align(r.name, LV_ALIGN_TOP_LEFT, 0, y);
  lv_obj_align(r.sub, LV_ALIGN_TOP_LEFT, 0, y + r.largeNameH);
}

// Icon left; name (nameH tall, 0 = hidden) over the sub line (subH, 0 = hidden).
static void placeLarge(TileRt& r, int px, int ch, int nameH, int subH) {
  fitChip(r, px, px);
  lv_obj_align(r.chip, LV_ALIGN_LEFT_MID, 0, 0);
  showObj(r.chip, true);
  const int x = px + LARGE_GAP;
  lv_obj_set_style_pad_left(r.name, x, 0);
  lv_obj_set_style_pad_left(r.sub, x, 0);
  lv_obj_set_style_pad_right(r.sub, 0, 0);
  lv_obj_set_style_text_align(r.sub, LV_TEXT_ALIGN_LEFT, 0);
  r.largeH = ch;
  r.largeNameH = nameH;
  placeLargeText(r, subH);
  showObj(r.name, nameH > 0);
  showObj(r.sub, subH > 0);
  r.nameFont = nullptr;  // a new name refits the whole tile (applyHaToTile)
  r.largeFit = true;
}

// The longest start of text that fits w with "..." after it; LVGL dots cut a too long first word to "W...".
static String shortName(const char* text, const lv_font_t* f, int w) {
  if (textW(text, f) <= w) return text;
  const String all = text;
  const int room = w - textW("...", f);
  size_t fit = 0;
  for (size_t i = 1; i <= all.length(); i++) {
    if (i < all.length() && (all[i] & 0xC0) == 0x80) continue;  // inside a UTF-8 character
    if (textW(all.substring(0, i).c_str(), f) > room) break;
    fit = i;
  }
  String s = all.substring(0, fit);
  s.trim();
  return s + "...";
}

// "stateText": "hide" leaves the state line out, but not "Unavailable".
static bool stateShown(const TileRt& r) { return !r.def->hideState || r.gone; }

static bool fitSensorLarge(TileRt& r, int cw, int ch) {
  const int px = largeRoom(r, cw, ch);
  if (!px || r.detail) return false;
  const bool name = !r.def->noName;
  struct Opt {
    const lv_font_t* val;
    const lv_font_t* name;
  };
  static const Opt kNamed[] = {{&deck_font_28, &deck_font_20}, {&deck_font_28, &deck_font_14},
                               {&deck_font_20, &deck_font_14}, {&deck_font_20, &deck_font_12}};
  static const Opt kBare[] = {{&lv_font_montserrat_40, nullptr}, {&deck_font_28, nullptr}, {&deck_font_20, nullptr}};
  const Opt* opts = name ? kNamed : kBare;
  const int count = name ? LV_ARRAYLEN(kNamed) : LV_ARRAYLEN(kBare);
  const Opt* o = nullptr;
  for (int i = 0; i < count && !o; i++)
    if (lineH(opts[i].val) + (opts[i].name ? lineH(opts[i].name) : 0) <= ch) o = &opts[i];
  if (!o) return false;
  const int tw = cw - px - LARGE_GAP;
  showObj(r.detail, false);
  r.chipRoom = 0;
  setFont(r.sub, o->val);
  if (name) {
    const lv_font_t* big = sizedName(r, &deck_font_20);
    const bool asked = s_cfg.nameSize != NAME_AUTO && big && lineH(o->val) + lineH(big) <= ch;
    r.nameFont = asked ? big : sizedName(r, o->name) ? sizedName(r, o->name) : &deck_font_14;
    r.nameArea = lineH(r.nameFont);
    r.nameW = tw;
    fitNameText(r);
    setText(r.name, shortName(tileNameText(r), lv_obj_get_style_text_font(r.name, LV_PART_MAIN), tw).c_str());
  }
  // The name font fitNameText settled on, which may be smaller than o->name.
  placeLarge(r, px, ch, name ? lineH(lv_obj_get_style_text_font(r.name, LV_PART_MAIN)) : 0, lineH(o->val));
  r.valFont = o->val;
  r.valW = tw;
  fitValue(r);
  return true;
}

// Button, switch or slider: the name with the state under it; a longer name
// on two lines drops the state where both do not fit (the fill shows on and off).
static bool fitButtonLarge(TileRt& r, int cw, int ch) {
  const int px = largeRoom(r, cw, ch, cw > ch ? LARGE_TEXT_MIN : LARGE_TEXT_TALL);
  if (!px || r.def->climateTemps == CLIMATE_TEMPS_STACKED) return false;
  // Only an action with no entity, PC command or "sub" never gets a state text.
  const TileDef& d = *r.def;
  const bool state =
      stateShown(r) && (d.type != TILE_ACTION || d.sub.length() || d.entity.length() || d.tap.kind == ACT_PC);
  const char* text = tileNameText(r);
  const bool named = text[0];
  const int tw = cw - px - LARGE_GAP;
  struct Opt {
    const lv_font_t* name;
    int lines;
    const lv_font_t* sub;  // null: no state line
  };
  static const Opt kOpts[] = {{&deck_font_20, 1, &deck_font_14}, {&deck_font_14, 1, &deck_font_14},
                              {&deck_font_20, 2, &deck_font_14}, {&deck_font_14, 2, &deck_font_14},
                              {&deck_font_20, 2, nullptr},       {&deck_font_14, 2, nullptr},
                              {&deck_font_12, 2, nullptr},       {&deck_font_12, 1, &deck_font_12}};
  // "nameSize": "medium" and "large" try every layout with their size before a smaller name.
  const int passes = s_cfg.nameSize >= NAME_MEDIUM ? 2 : 1;
  for (int i = 0; i < passes * (int)LV_ARRAYLEN(kOpts); i++) {
    const Opt& o = kOpts[i % LV_ARRAYLEN(kOpts)];
    const lv_font_t* nf = sizedName(r, o.name);
    if (!nf || (i < (passes - 1) * (int)LV_ARRAYLEN(kOpts) && o.name != &deck_font_20)) continue;
    const lv_font_t* sf = state ? o.sub : nullptr;
    const int nameH = named ? textH(nf, o.lines) : 0;
    const int subH = sf ? lineH(sf) : 0;
    const bool last = &o == &kOpts[LV_ARRAYLEN(kOpts) - 1];
    if (nameH + subH > ch || (named && !last && !nameFits(text, nf, tw, o.lines))) continue;
    fitName(r.name, nf, o.lines);
    if (sf) setFont(r.sub, sf);
    r.nameW = tw;
    const String shown = last ? shortName(text, nf, tw) : String(text);
    setText(r.name, shown.c_str());
    // The real height: a name that fits one line takes one even where two are allowed.
    lv_point_t s;
    lv_text_get_size(&s, shown.c_str(), nf, 0, NAME_LINE_SP, tw, LV_TEXT_FLAG_NONE);
    placeLarge(r, px, ch, LV_MIN((int)s.y, nameH), subH);
    return true;
  }
  return false;
}

// No name: the icon alone, centred and as large as fits; the fill still shows on and off.
// Climate keeps its temperatures, covers and presets their buttons.
static bool fitButtonBare(TileRt& r, int cw, int ch) {
  const TileDef& d = *r.def;
  if (!tileNameless(d) || iconOff(r) || r.presetBtns[0] || d.type == TILE_COVER ||
      entityDomain(d.entity) == "climate")
    return false;
  const int room = LV_MIN(cw, ch);
  int size, px;
  if (d.iconPlain && r.anim) {  // an image, not a font slot: any size
    px = size = LV_MIN(room, ANIM_MAX_PX) & ~1;
  } else if (d.iconPlain) {  // the glyph is the icon
    px = room >= LARGE_ICON ? LARGE_ICON : room >= 28 ? 28 : room >= 20 ? 20 : 16;
    size = px;
  } else {  // a circle with the glyph at two thirds, as the 30 px chip has
    size = LV_MIN(room, 72);
    px = size >= 72 ? LARGE_ICON : size >= 42 ? 28 : size >= 30 ? 20 : 16;
  }
  r.largeFit = false;
  r.nameFont = nullptr;
  fitChip(r, size, px);
  lv_obj_center(r.chip);
  showObj(r.chip, true);
  showObj(r.name, false);
  showObj(r.sub, false);
  return true;
}

// "iconStyle": "text" (#28): no icon, the name centred in the largest font it fits,
// the state small under it where there is room.
static bool fitButtonText(TileRt& r, int cw, int ch) {
  const TileDef& d = *r.def;
  if (!d.nameCenter || tileNameless(d) || isClimateTile(r)) return false;
  setText(r.name, tileNameText(r));
  const char* text = tileNameText(r);
  const lv_font_t* sf = ch >= 70 ? &deck_font_14 : &deck_font_12;
  const bool state = stateShown(r) && (d.type != TILE_ACTION || d.sub.length());
  const int subLines = d.climateTemps == CLIMATE_TEMPS_STACKED ? 2 : 1;
  const int subH = state && ch >= (subLines + 1) * lineH(&deck_font_12) + 4 ? subLines * lineH(sf) : 0;
  const int tw = cw - 8;  // the label is inside the tile border, up to 4 px a side
  const lv_font_t* f = &deck_font_12;
  int lines = 1;
  for (const lv_font_t* c : {&deck_font_28, &deck_font_20, &deck_font_14, &deck_font_12}) {
    f = c;
    lines = LV_MAX(1, linesIn(c, ch - subH));
    if (nameFits(text, c, tw, lines) && lineH(c) <= ch - subH) break;
  }
  fitName(r.name, f, lines);
  lv_obj_set_style_pad_left(r.name, 0, 0);
  lv_obj_set_style_text_align(r.name, LV_TEXT_ALIGN_CENTER, 0);
  lv_point_t s;
  lv_text_get_size(&s, text, f, 0, NAME_LINE_SP, tw, LV_TEXT_FLAG_NONE);
  const int nh = LV_MIN((int)s.y, textH(f, lines)), y = LV_MAX(0, (ch - nh - subH) / 2);
  lv_obj_align(r.name, LV_ALIGN_TOP_MID, 0, y);
  showObj(r.chip, false);
  showObj(r.name, true);
  if (subH) {
    setFont(r.sub, sf);
    lv_obj_set_size(r.sub, lv_pct(100), subH);
    lv_obj_set_style_pad_left(r.sub, 0, 0);
    lv_obj_set_style_text_align(r.sub, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(r.sub, LV_ALIGN_TOP_MID, 0, y + nh);
  }
  showObj(r.sub, subH > 0);
  r.nameFont = nullptr;  // a new name refits the whole tile (setTileName)
  r.largeFit = true;
  return true;
}

// No state line on a tile about as wide as tall: the icon in the middle, the name centred under it.
static bool fitButtonCentred(TileRt& r, int cw, int ch) {
  const TileDef& d = *r.def;
  if (stateShown(r) || tileNameless(d) || iconOff(r) || cw * 2 > ch * 3) return false;
  const char* text = tileNameText(r);
  struct Opt {
    const lv_font_t* font;
    int lines;
  };
  static const Opt kOpts[] = {{&deck_font_20, 1}, {&deck_font_14, 1}, {&deck_font_12, 1}, {&deck_font_14, 2}, {&deck_font_12, 2}};
  constexpr int GAP = 2, ICON_MIN = 22;
  for (const Opt& o : kOpts) {
    const lv_font_t* nf = sizedName(r, o.font);
    if (!nf || (nf == &deck_font_20 && ch < 90)) continue;
    const int nameH = textH(nf, o.lines), room = LV_MIN(cw, ch - nameH - GAP);
    if (room < ICON_MIN || !nameFits(text, nf, cw, o.lines)) continue;
    int size = room >= 30 ? 30 : 22, px = 0;
    if (d.iconPlain) {
      const int big = d.iconLarge ? largePx(r, room) : room >= LARGE_ICON ? LARGE_ICON : 0;
      px = size = big ? big : r.anim ? room & ~1 : room >= 28 ? 28 : 20;  // an image: any size
    }
    const int y = LV_MAX(0, (ch - size - GAP - nameH) / 2);
    setText(r.name, text);
    fitChip(r, size, px);
    lv_obj_align(r.chip, LV_ALIGN_TOP_MID, 0, y);
    fitName(r.name, nf, o.lines);
    lv_obj_set_width(r.name, cw);
    lv_obj_set_style_pad_left(r.name, 0, 0);
    lv_obj_set_style_text_align(r.name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(r.name, LV_ALIGN_TOP_MID, 0, y + size + GAP);
    showObj(r.chip, true);
    showObj(r.name, true);
    showObj(r.sub, false);
    r.nameFont = nullptr;  // a new name refits the whole tile (setTileName)
    r.largeFit = true;
    return true;
  }
  return false;
}

// Action, toggle and slider: icon top left, state top right, name at the
// bottom; a one-line row on short wide tiles; the icon alone on tiny ones.
void fitButton(TileRt& r, int cw, int ch) {
  if (fitButtonText(r, cw, ch)) return;
  if (fitButtonBare(r, cw, ch)) return;
  if (fitButtonCentred(r, cw, ch)) return;
  lv_obj_set_style_text_align(r.name, LV_TEXT_ALIGN_LEFT, 0);
  if (fitButtonLarge(r, cw, ch)) return;
  r.largeFit = false;
  setText(r.name, tileNameText(r));  // the whole name back after a shortened large one
  lv_obj_set_style_pad_left(r.name, 0, 0);
  struct Opt {
    int chip;
    const lv_font_t* font;
    int lines;
    bool wideOnly;
  };
  // "Large" with no room beside the icon: the same layout with the large icon first.
  static const Opt kOpts[] = {  // chip 0 = the large icon
      {0, &deck_font_20, 2, true}, {0, &deck_font_20, 1, true},
      {0, &deck_font_14, 2, false}, {0, &deck_font_14, 1, false},
      {30, &deck_font_20, 2, true}, {30, &deck_font_20, 1, true}, {30, &deck_font_14, 2, false},
      {22, &deck_font_12, 2, false}, {30, &deck_font_14, 1, false}, {22, &deck_font_12, 1, false},
  };
  // "icon": "none" keeps the layout and leaves the icon's corner empty.
  const bool icon = !iconOff(r);
  showObj(r.chip, icon);
  // Climate "stacked": two state lines, under the icon when "Heat 21.5°" does not fit beside it.
  const bool stacked = r.def->climateTemps == CLIMATE_TEMPS_STACKED;
  const String sample = stacked ? climateWord("heat") + " " + formatTemp(21.5f) : String();
  const bool large = r.def->iconLarge && icon && !r.presetBtns[0];
  for (const Opt& o : kOpts) {
    const lv_font_t* nf = sizedName(r, o.font);
    if (cw < 40 || !nf || (o.wideOnly && nf == &deck_font_20 && cw < WIDE_W)) continue;
    // Above 48 px only where the tile is wide enough and stacked state lines keep their place.
    const int most = stacked ? LARGE_ICON : LV_MAX(cw, LARGE_ICON);
    const int big = o.chip || !large ? 0 : largePx(r, LV_MIN(most, ch - textH(nf, o.lines)));
    const int chip = big ? big : o.chip;
    if (!chip) continue;
    // The state beside the icon, smaller or gone when "Off" would not fit.
    const int room = cw - chip - 6;
    const char* off = tx(L_OFF);
    const lv_font_t* sf = chip >= 30 && textW(off, &deck_font_14) <= room ? &deck_font_14 : &deck_font_12;
    const int subH = lineH(sf) * (stacked ? 2 : 1);
    bool under = stacked && textW(sample.c_str(), sf) > room;
    if (under && chip + 2 + subH + textH(nf, o.lines) > ch) under = false;
    const int top = under ? chip + 2 + subH : LV_MAX(chip, subH);
    if (top + textH(nf, o.lines) > ch) continue;
    fitChip(r, chip, big);
    lv_obj_align(r.chip, LV_ALIGN_TOP_LEFT, 0, 0);
    r.nameFont = nf;
    r.nameArea = ch - top;
    r.nameW = cw;
    fitNameText(r);
    lv_obj_align(r.name, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    setFont(r.sub, sf);
    lv_obj_set_size(r.sub, lv_pct(100), subH);
    lv_obj_set_style_pad_left(r.sub, icon && !under ? chip + 6 : 0, 0);  // clear of the icon
    lv_obj_set_style_text_align(r.sub, under ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(r.sub, LV_ALIGN_TOP_RIGHT, 0, under ? chip + 2 : LV_MAX(0, (chip - subH) / 2));
    showObj(r.name, true);
    showObj(r.sub, stateShown(r) && (under || textW(off, sf) <= room));
    return;
  }
  r.nameFont = nullptr;
  if (cw >= 80) {
    fitChip(r, 22);
    lv_obj_align(r.chip, LV_ALIGN_LEFT_MID, 0, 0);
    const bool state = cw >= 140 && stateShown(r);
    const int nameX = icon ? 28 : 0;
    fitName(r.name, &deck_font_12, 1);
    lv_obj_set_width(r.name, cw - nameX - (state ? 48 : 0));
    lv_obj_align(r.name, LV_ALIGN_LEFT_MID, nameX, 0);
    setFont(r.sub, &deck_font_12);
    lv_obj_set_size(r.sub, 44, lineH(&deck_font_12));
    lv_obj_set_style_pad_left(r.sub, 0, 0);
    lv_obj_set_style_text_align(r.sub, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(r.sub, LV_ALIGN_RIGHT_MID, 0, 0);
    showObj(r.name, true);
    showObj(r.sub, state);
    return;
  }
  showObj(r.sub, false);
  if (!icon) {  // too small for the icon alone: the name takes its place
    fitName(r.name, &deck_font_12, LV_MAX(1, linesIn(&deck_font_12, ch)));
    lv_obj_set_width(r.name, cw);
    lv_obj_center(r.name);
    showObj(r.name, true);
    return;
  }
  const int s = LV_MIN(30, LV_MIN(cw, ch));
  fitChip(r, s);
  lv_obj_center(r.chip);
  showObj(r.name, false);
}

void fitDetail(TileRt& r, const lv_font_t* f, int w, lv_align_t align, int y, bool show) {
  if (!r.detail) return;
  showObj(r.detail, show);
  if (!show) return;
  setFont(r.detail, f);
  lv_obj_set_size(r.detail, w, lineH(f));
  lv_obj_align(r.detail, align, 0, y);
}

constexpr int ROW_BAR_MIN = 20;

// Sensor rows: labels and values take what they need, the bar the rest.
void layoutRows(TileRt& r) {
  const lv_font_t* f = r.valFont;
  if (!f || !r.rows) return;
  const TileDef& d = *r.def;
  const int n = LV_MIN((int)lv_obj_get_child_count(r.rows), (int)d.rows.size());
  bool templated = false;
  for (int i = 0; i < n; i++) templated = templated || d.rows[i].value.length();
  // Row value templates give way to the plain reading when the bar would not fit.
  const int gap = 6;
  int labelW = 0, valueW = 0, barX = 0, barW = 0;
  for (int pass = templated ? 0 : 1; pass < 2; pass++) {
    labelW = 0;
    valueW = textW(("100" + rowUnit(d)).c_str(), f);
    for (int i = 0; i < n; i++) {
      lv_obj_t* box = lv_obj_get_child(r.rows, i);
      setText(lv_obj_get_child(box, 2), rowText(d, i, pass == 0).c_str());
      labelW = LV_MAX(labelW, textW(lv_label_get_text(lv_obj_get_child(box, 0)), f));
      valueW = LV_MAX(valueW, textW(lv_label_get_text(lv_obj_get_child(box, 2)), f));
    }
    valueW = LV_MIN(valueW, r.valW - labelW);
    barX = labelW ? labelW + gap : 0;
    barW = r.valW - barX - valueW - gap;
    if (barW >= ROW_BAR_MIN) break;
  }
  for (int i = 0; i < n; i++) {
    lv_obj_t* box = lv_obj_get_child(r.rows, i);
    lv_obj_t* label = lv_obj_get_child(box, 0);
    lv_obj_t* bar = lv_obj_get_child(box, 1);
    lv_obj_t* value = lv_obj_get_child(box, 2);
    lv_obj_set_size(box, r.valW, r.rowH);
    lv_obj_set_pos(box, 0, i * r.rowH);
    setFont(label, f);
    setFont(value, f);
    lv_obj_set_size(label, labelW, lineH(f));
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_size(value, valueW, lineH(f));
    lv_obj_align(value, LV_ALIGN_RIGHT_MID, 0, 0);
    showObj(bar, barW >= ROW_BAR_MIN);
    lv_obj_set_size(bar, LV_MAX(barW, 0), 6);
    lv_obj_align(bar, LV_ALIGN_LEFT_MID, barX, 0);
  }
}

// Sensor rows: the name and icon on top, the rows sharing the space under it.
void fitRows(TileRt& r, int cw, int ch) {
  struct Opt {
    const lv_font_t* name;
    const lv_font_t* row;
  };
  static const Opt kOpts[] = {{&deck_font_20, &deck_font_20}, {&deck_font_14, &deck_font_20},
                              {&deck_font_14, &deck_font_14}, {&deck_font_14, &deck_font_12},
                              {&deck_font_12, &deck_font_12}};
  const int n = lv_obj_get_child_count(r.rows);
  const Opt* o = &kOpts[4];
  for (const Opt& k : kOpts)
    if (lineH(k.name) + n * lineH(k.row) <= ch) { o = &k; break; }
  showObj(r.sub, false);
  showObj(r.detail, false);
  const int chip = iconOff(r) ? 0 : lineH(o->name) >= 22 ? 22 : 18;
  if (chip) {
    fitChip(r, chip);
    lv_obj_align(r.chip, LV_ALIGN_TOP_RIGHT, 2, -2);
  }
  showObj(r.chip, chip > 0);
  r.chipRoom = 0;
  r.nameFont = nullptr;
  fitName(r.name, o->name, 1);
  lv_obj_set_width(r.name, chip ? cw - chip - 4 : cw);
  lv_obj_align(r.name, LV_ALIGN_TOP_LEFT, 0, -2);
  showObj(r.name, true);
  const int top = lineH(o->name);
  r.rowH = n ? LV_MAX(lineH(o->row), (ch - top) / n) : 0;
  lv_obj_set_size(r.rows, cw, ch - top);
  lv_obj_align(r.rows, LV_ALIGN_TOP_LEFT, 0, top);
  r.valFont = o->row;
  r.valW = cw;
  layoutRows(r);
}

// Sensor: the reading big at the top with a small icon top right, the name
// under it; a row (name left, reading right) on short tiles.
void fitSensor(TileRt& r, int cw, int ch) {
  if (r.rows) {
    fitRows(r, cw, ch);
    return;
  }
  if (fitSensorLarge(r, cw, ch)) return;
  r.largeFit = false;
  setText(r.name, tileNameText(r));
  lv_obj_set_style_pad_left(r.sub, 0, 0);
  lv_obj_set_style_pad_left(r.name, 0, 0);
  struct Opt {
    const lv_font_t* val;
    const lv_font_t* name;
    int lines;
    bool wideOnly;
  };
  static const Opt kOpts[] = {
      {&deck_font_28, &deck_font_20, 2, true},  {&deck_font_28, &deck_font_20, 1, true},
      {&deck_font_28, &deck_font_14, 1, true},  {&deck_font_20, &deck_font_14, 2, false},
      {&deck_font_20, &deck_font_12, 2, false}, {&deck_font_20, &deck_font_14, 1, false},
      {&deck_font_20, &deck_font_12, 1, false}, {&deck_font_14, &deck_font_12, 1, false},
  };
  for (int pass = r.detail ? 0 : 1; pass < 2; pass++)
  for (const Opt& o : kOpts) {
    const lv_font_t* df = o.val == &deck_font_28 ? &deck_font_14 : &deck_font_12;
    const int dh = pass ? 0 : lineH(df);
    if ((o.wideOnly && cw < WIDE_W) || lineH(o.val) + textH(o.name, o.lines) + dh > ch) continue;
    const int chip = iconOff(r) ? 0 : o.val == &deck_font_14 ? 18 : 22;
    if (chip) {
      fitChip(r, chip);
      lv_obj_align(r.chip, LV_ALIGN_TOP_RIGHT, 2, -2);
    }
    showObj(r.chip, chip > 0);
    lv_obj_set_style_pad_right(r.sub, 0, 0);
    setFont(r.sub, o.val);
    lv_obj_set_size(r.sub, lv_pct(100), lineH(o.val));
    lv_obj_set_style_text_align(r.sub, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(r.sub, LV_ALIGN_TOP_LEFT, 0, 0);
    r.valFont = o.val;
    r.valW = cw - chip;
    r.chipRoom = chip;
    fitValue(r);
    const lv_font_t* nf = sizedName(r, o.name);
    r.nameFont = nf ? nf : &deck_font_14;
    r.nameArea = ch - lineH(o.val) - dh;
    r.nameW = cw;
    fitNameText(r);
    lv_obj_align(r.name, LV_ALIGN_BOTTOM_LEFT, 0, -dh);
    showObj(r.name, true);
    fitDetail(r, df, cw, LV_ALIGN_BOTTOM_LEFT, 0, !pass);
    return;
  }
  const lv_font_t* vf = ch >= lineH(&deck_font_20) ? &deck_font_20 : &deck_font_14;
  showObj(r.detail, false);
  showObj(r.chip, false);
  r.chipRoom = 0;
  r.nameFont = nullptr;
  lv_obj_set_style_pad_right(r.sub, 0, 0);
  lv_obj_set_style_text_align(r.sub, LV_TEXT_ALIGN_RIGHT, 0);
  const bool name = cw >= 80;
  lv_obj_set_size(r.sub, name ? cw / 2 : cw, lineH(vf));
  lv_obj_align(r.sub, name ? LV_ALIGN_RIGHT_MID : LV_ALIGN_CENTER, 0, 0);
  r.valFont = vf;
  r.valW = name ? cw / 2 : cw;
  fitValue(r);
  fitName(r.name, &deck_font_12, 1);
  lv_obj_set_width(r.name, cw - cw / 2 - 4);
  lv_obj_align(r.name, LV_ALIGN_LEFT_MID, 0, 0);
  showObj(r.name, name);
}

// The largest font from `from` down that fits text in room, null if none.
const lv_font_t* valueFont(const lv_font_t* from, const char* text, int room) {
  static const lv_font_t* const kSteps[] = {&lv_font_montserrat_40, &deck_font_28, &deck_font_20,
                                            &deck_font_14, &deck_font_12};
  bool on = false;
  for (const lv_font_t* s : kSteps) {
    on = on || s == from;
    if (s == &lv_font_montserrat_40 && !langAscii(text)) continue;  // no accented letters in it
    if (on && textW(text, s) <= room) return s;
  }
  return nullptr;
}

void setWidth(lv_obj_t* o, int w) {
  if (lv_obj_get_style_width(o, LV_PART_MAIN) != w) lv_obj_set_width(o, w);
}

constexpr int ROW_VIZ_MIN = 40;

int rowNameW(const TileRt& r) {
  const int t = textW(lv_label_get_text(r.name), lv_obj_get_style_text_font(r.name, LV_PART_MAIN)) +
                lv_obj_get_style_pad_left(r.name, LV_PART_MAIN);
  return LV_MIN(t, r.valW * 2 / 5);
}

// Chart or bar width between the name and the widest number seen (at least two
// digits): it shrinks once when the value grows and never widens back.
int rowVizW(const TileRt& r, const lv_font_t* f, int unitW) {
  const int most = textW(r.rowMax[0] ? r.rowMax : "00", f);
  const int valueW = LV_MAX(textW(lv_label_get_text(r.sub), f), most) + unitW;
  return r.valW - rowNameW(r) - valueW - 16;
}

// Remembers the widest number with its digits as zeros. State words
// ("Unavailable" before HA answers) do not count.
void noteRowValue(TileRt& r, const char* text, const lv_font_t* f) {
  if (!isdigit((unsigned char)text[*text == '-'])) return;
  char z[sizeof(r.rowMax)];
  size_t n = 0;
  for (; text[n] && n < sizeof(z) - 1; n++) z[n] = isdigit((unsigned char)text[n]) ? '0' : text[n];
  z[n] = 0;
  if (!r.rowMax[0] || textW(z, f) > textW(r.rowMax, f)) memcpy(r.rowMax, z, n + 1);
}

// Row: the name gets what the value leaves, or on a wide row shares it with
// the chart or bar.
void layoutRow(TileRt& r, const lv_font_t* f, int unitW) {
  const int w = r.row == 2 ? rowVizW(r, f, unitW) : 0;
  const bool viz = w >= ROW_VIZ_MIN;
  if (r.row == 2) showObj(r.viz, viz);
  if (!viz) {
    setWidth(r.name, LV_MAX(0, r.valW - textW(lv_label_get_text(r.sub), f) - unitW - 8));
    return;
  }
  const int nameW = rowNameW(r);
  const int x = nameW ? nameW + 10 : 0;
  setWidth(r.name, nameW);
  setWidth(r.viz, w);
  if (lv_obj_get_style_x(r.viz, LV_PART_MAIN) != x) lv_obj_align(r.viz, LV_ALIGN_LEFT_MID, x, 0);
}

// Sensor reading or metric value: the largest font, from the fitted one down,
// that fits the room left next to the unit. The unit sits on the value's
// baseline, never larger than the value, and goes when nothing fits beside it.
void fitValue(TileRt& r) {
  if (!r.valFont) return;
  const char* text = lv_label_get_text(r.sub);
  int room = r.valW;
  if (r.besideName)
    room -= LV_MIN(textW(lv_label_get_text(r.name), lv_obj_get_style_text_font(r.name, LV_PART_MAIN)) +
                       lv_obj_get_style_pad_left(r.name, LV_PART_MAIN),
                   r.valW * (r.row ? 35 : 55) / 100) + 8;
  // A sensor's icon gives way when the reading does not fit beside it.
  if (r.chipRoom) {
    const bool chip = textW(text, r.valFont) <= room;
    showObj(r.chip, chip);
    lv_obj_set_style_pad_right(r.sub, chip ? r.chipRoom : 0, 0);
    if (!chip) room += r.chipRoom;
  }
  const lv_font_t* uf = r.unitFont;
  int unitW = r.unit && uf ? 4 + textW(lv_label_get_text(r.unit), uf) : 0;
  const lv_font_t* f = valueFont(r.valFont, text, room - unitW);
  // A large unit shrinks before the number does.
  if (unitW && uf == &deck_font_20 && f != r.valFont) {
    uf = &deck_font_14;
    unitW = 4 + textW(lv_label_get_text(r.unit), uf);
    f = valueFont(r.valFont, text, room - unitW);
  }
  bool unit = unitW > 0;
  if (!f && unit) {
    unit = false;
    f = valueFont(r.valFont, text, room);
  }
  if (!f) f = &deck_font_12;
  if (r.row == 2) noteRowValue(r, text, f);
  // A wide row gives up the largest value font for its chart or bar.
  if (r.row == 2 && f == &deck_font_28 && rowVizW(r, f, unit ? unitW : 0) < ROW_VIZ_MIN) f = &deck_font_20;
  setFont(r.sub, f);
  // A smaller reading stays centred beside the large icon (by its real height: a text may have two lines).
  if (r.largeFit) {
    lv_point_t s;
    lv_text_get_size(&s, text, f, 0, 0, r.valW, LV_TEXT_FLAG_NONE);
    const int h = LV_MAX(1, LV_MIN((int)s.y, r.largeH - r.largeNameH));
    if (lv_obj_get_style_height(r.sub, LV_PART_MAIN) != h) placeLargeText(r, h);
  }
  if (r.unit && uf) {
    showObj(r.unit, unit);
    if (lineH(uf) >= lineH(f)) uf = &deck_font_12;
    setFont(r.unit, uf);
    const int pad = LV_MAX(0, f->base_line - uf->base_line);
    if (lv_obj_get_style_pad_bottom(r.unit, LV_PART_MAIN) != pad) lv_obj_set_style_pad_bottom(r.unit, pad, 0);
  }
  if (r.row) layoutRow(r, f, unit ? unitW : 0);
}

// Sizes a metric's or chart sensor's icon to px; false = nothing to show.
static bool sizeMetricIcon(TileRt& r, int px) {
  if (px != r.iconPx) {
    r.iconPx = px;
    if (r.anim) animFit(r, px);
    else if (r.def->icon.length()) r.iconCp = showIcon(r.icon, *r.def, nullptr, false, px, 0);
  }
  if (r.chip) lv_obj_set_size(r.chip, px, px);
  return r.anim || r.iconCp;
}

// Metric or chart sensor icon before the name, sized to the name's line.
static void fitMetricIcon(TileRt& r, const lv_font_t* nf) {
  if (!r.icon) return;
  const int px = lineH(nf) >= 24 ? 20 : 16;
  const bool shown = sizeMetricIcon(r, px);
  lv_obj_t* o = r.chip ? r.chip : r.icon;
  if (lv_obj_get_parent(o) != r.name) lv_obj_set_parent(o, r.name);
  showObj(o, shown);
  const int pad = shown ? px + 4 : 0;
  if (lv_obj_get_style_pad_left(r.name, LV_PART_MAIN) != pad) lv_obj_set_style_pad_left(r.name, pad, 0);
  lv_obj_align(o, LV_ALIGN_LEFT_MID, -pad, 0);  // children sit in the padded area
}

// Digits have no accents or descenders: a quarter of the value's line box is air.
constexpr int METRIC_BIG_W = 120;  // content width that earns the 40 px number
static int digitsH(const lv_font_t* f) { return lineH(f) * 3 / 4; }

// "iconStyle": "large" on a number metric, as fitSensorLarge: the icon left of the name
// and the number; on a tall tile above the number, which then has the whole width.
static bool fitMetricLarge(TileRt& r, int cw, int ch) {
  if (!r.chip || (r.viz && cw >= WIDE_W)) return false;  // a narrow tile shows no chart or bar
  const int px = largeRoom(r, cw, ch);
  if (!px || !sizeMetricIcon(r, px)) return false;
  const int x = px + LARGE_GAP, tw = cw - x;
  const bool tall = ch >= px + LARGE_GAP + lineH(&lv_font_montserrat_40);
  struct Opt {
    const lv_font_t* val;
    const lv_font_t* name;
  };
  static const Opt kOpts[] = {{&lv_font_montserrat_40, &deck_font_20}, {&deck_font_28, &deck_font_20},
                              {&deck_font_28, &deck_font_14}, {&deck_font_20, &deck_font_14},
                              {&deck_font_20, &deck_font_12}};
  const char* text = tileNameText(r);
  const Opt* o = nullptr;
  const lv_font_t* nf = nullptr;
  for (const Opt& k : kOpts) {
    const bool last = &k == &kOpts[LV_ARRAYLEN(kOpts) - 1];
    const lv_font_t* f = sizedName(r, k.name);
    if (!f || (!tall && digitsH(k.val) + lineH(f) > ch)) continue;
    o = &k;
    nf = f;
    if (last || nameFits(text, f, tw, 1)) break;
  }
  if (!o) return false;
  // On a tall tile only the name's width counts, so its size does not hold the number back.
  const lv_font_t* vf = tall ? &lv_font_montserrat_40 : o->val;
  if (lv_obj_get_parent(r.chip) != r.obj) lv_obj_set_parent(r.chip, r.obj);
  showObj(r.chip, true);
  setText(r.name, text);
  setFont(r.name, nf);
  lv_obj_set_style_pad_left(r.name, 0, 0);
  lv_obj_set_size(r.name, tw, lineH(nf));
  lv_obj_t* row = lv_obj_get_parent(r.sub);
  if (tall) {
    lv_obj_align(r.chip, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_align(r.name, LV_ALIGN_TOP_LEFT, x, (px - lineH(nf)) / 2);
    lv_obj_align(row, LV_ALIGN_BOTTOM_LEFT, 0, 2);
  } else {
    const int y = LV_MAX(0, (ch - lineH(nf) - digitsH(vf)) / 2);
    lv_obj_align(r.chip, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(r.name, LV_ALIGN_TOP_LEFT, x, y);
    lv_obj_align(row, LV_ALIGN_BOTTOM_LEFT, x, y + lineH(nf) + digitsH(vf) + vf->base_line - ch);
  }
  showObj(r.name, true);
  showObj(r.viz, false);
  r.besideName = false;
  r.row = 0;
  r.unitFont = vf == &lv_font_montserrat_40 ? &deck_font_20 : &deck_font_14;
  r.valFont = vf;
  r.valW = tall ? cw : tw;
  fitValue(r);
  return true;
}

// Metric rows: the name on top, the rows under it, the detail line at the
// bottom when there is room for it.
void fitMetricRows(TileRt& r, int cw, int ch) {
  struct Opt {
    const lv_font_t* name;
    const lv_font_t* row;
  };
  static const Opt kOpts[] = {{&deck_font_20, &deck_font_20}, {&deck_font_14, &deck_font_20},
                              {&deck_font_14, &deck_font_14}, {&deck_font_14, &deck_font_12},
                              {&deck_font_12, &deck_font_12}};
  const int n = lv_obj_get_child_count(r.rows);
  const Opt* o = &kOpts[4];
  bool detail = false;
  for (int pass = r.detail ? 0 : 1; pass < 2 && o == &kOpts[4]; pass++)
    for (const Opt& k : kOpts) {
      const int extra = pass ? 0 : lineH(k.row == &deck_font_20 ? &deck_font_14 : &deck_font_12);
      if (lineH(k.name) + n * lineH(k.row) + extra <= ch) {
        o = &k;
        detail = !pass;
        break;
      }
    }
  showObj(r.sub, false);
  fitName(r.name, o->name, 1);
  fitMetricIcon(r, o->name);
  lv_obj_set_width(r.name, cw);
  lv_obj_align(r.name, LV_ALIGN_TOP_LEFT, 0, -2);
  showObj(r.name, true);
  const lv_font_t* df = o->row == &deck_font_20 ? &deck_font_14 : &deck_font_12;
  fitDetail(r, df, cw, LV_ALIGN_BOTTOM_LEFT, 0, detail);
  const int top = lineH(o->name), bottom = detail ? lineH(df) : 0;
  r.rowH = n ? LV_MAX(lineH(o->row), (ch - top - bottom) / n) : 0;
  lv_obj_set_size(r.rows, cw, ch - top - bottom);
  lv_obj_align(r.rows, LV_ALIGN_TOP_LEFT, 0, top);
  r.valFont = o->row;
  r.valW = cw;
  layoutRows(r);
  // Rows past the bottom go whole rather than cut in half.
  for (int i = 0; i < n; i++) showObj(lv_obj_get_child(r.rows, i), (i + 1) * r.rowH <= ch - top - bottom);
}

// PC metric: a chart or bar under a smaller number on wide tiles with the
// room, else the name on top and the number big at the bottom, else a row
// (a wide one keeps the chart or bar, between the name and the number).
void fitMetric(TileRt& r, int cw, int ch) {
  if (r.rows) {
    fitMetricRows(r, cw, ch);
    return;
  }
  if (fitMetricLarge(r, cw, ch)) return;
  const TileDef& d = *r.def;
  lv_obj_t* row = lv_obj_get_parent(r.sub);
  // Bar: name, number and the 8 px bar stacked; chart: the line under the number.
  // A large icon takes the left side where the chart or bar stays wide enough; a low bar
  // then lies under the name and the number, as a chart does.
  const lv_font_t* nf = ch >= 64 ? &deck_font_20 : &deck_font_14;
  const bool wideViz = r.viz && cw >= WIDE_W;
  const bool stacked = d.style == METRIC_BAR && ch >= lineH(nf) + digitsH(&deck_font_28) + 10;
  int icon = wideViz && r.chip && ch >= 44 ? largeRoom(r, cw, ch, WIDE_W) : 0;
  if (icon && !sizeMetricIcon(r, icon)) icon = 0;
  const bool viz = wideViz && (icon || (d.style == METRIC_BAR ? stacked : ch >= 44));
  showObj(r.viz, viz);
  r.besideName = viz && !stacked;
  r.row = 0;
  if (viz) {
    // On a tall tile the icon sits beside the name only, the rest keeps the whole width.
    const bool tall = icon && ch >= icon + LARGE_GAP + 64;
    const int x = icon ? icon + LARGE_GAP : 0, tw = cw - x, vx = tall ? 0 : x;
    if (icon) {
      const lv_font_t* asked = s_cfg.nameSize == NAME_AUTO ? nullptr : sizedName(r, &deck_font_20);
      if (asked && lineH(asked) < lineH(&deck_font_20)) nf = asked;  // as on the tiles around it
      if (lv_obj_get_parent(r.chip) != r.obj) lv_obj_set_parent(r.chip, r.obj);
      lv_obj_align(r.chip, tall ? LV_ALIGN_TOP_LEFT : LV_ALIGN_LEFT_MID, 0, 0);
      showObj(r.chip, true);
      lv_obj_set_style_pad_left(r.name, 0, 0);
    } else {
      fitMetricIcon(r, nf);
    }
    setFont(r.name, nf);
    lv_obj_set_size(r.name, stacked ? tw : tw * 55 / 100, lineH(nf));
    lv_obj_align(r.name, LV_ALIGN_TOP_LEFT, x, tall ? (icon - lineH(nf)) / 2 : -2);
    const bool big = ch >= 100;
    r.unitFont = big ? &deck_font_20 : &deck_font_14;
    r.valFont = big ? &lv_font_montserrat_40 : &deck_font_28;
    lv_obj_set_width(r.viz, cw - vx);
    lv_obj_align(r.viz, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    r.valW = stacked ? cw - vx : tw;
    if (stacked) lv_obj_align(row, LV_ALIGN_BOTTOM_LEFT, vx, -10);
    else lv_obj_align(row, LV_ALIGN_TOP_RIGHT, 0, -6);
    if (d.style == METRIC_BAR) {
      lv_obj_set_height(r.viz, 8);
    } else {
      const int top = lineH(nf) - 2 + lineH(&deck_font_12);
      const bool detail = r.detail && ch - top >= 24;
      lv_obj_set_height(r.viz, LV_MIN(ch * 62 / 100, detail ? ch - top : tall ? ch - icon - 4 : ch - 22));
      fitDetail(r, &deck_font_12, cw * 55 / 100, LV_ALIGN_TOP_LEFT, lineH(nf) - 2, detail);
    }
    showObj(r.name, true);
    fitValue(r);
    return;
  }
  struct Opt {
    const lv_font_t* name;
    const lv_font_t* val;
    const lv_font_t* unit;
    bool wideOnly;
  };
  static const Opt kOpts[] = {
      {&deck_font_20, &lv_font_montserrat_40, &deck_font_20, true},
      {&deck_font_14, &deck_font_28, &deck_font_14, false},
      {&deck_font_12, &deck_font_20, &deck_font_12, false},
  };
  for (int pass = r.detail ? 0 : 1; pass < 2 && !wideViz; pass++)
  for (const Opt& o : kOpts) {
    const int dh = pass ? 0 : lineH(&deck_font_12);
    if ((o.wideOnly && cw < METRIC_BIG_W) || lineH(o.name) + dh + digitsH(o.val) > ch) continue;
    setFont(r.name, o.name);
    fitMetricIcon(r, o.name);
    lv_obj_set_size(r.name, lv_pct(100), lineH(o.name));
    lv_obj_align(r.name, LV_ALIGN_TOP_LEFT, 0, -2);
    r.unitFont = o.unit;
    r.valFont = o.val;
    r.valW = cw;
    lv_obj_align(row, LV_ALIGN_BOTTOM_LEFT, 0, 2);
    showObj(r.name, true);
    fitDetail(r, &deck_font_12, cw, LV_ALIGN_TOP_LEFT, lineH(o.name) - 2, !pass);
    fitValue(r);
    return;
  }
  showObj(r.detail, false);
  const bool name = cw >= 80;
  const lv_font_t* rf = cw >= WIDE_W && ch >= lineH(&deck_font_14) ? &deck_font_14 : &deck_font_12;
  setFont(r.name, rf);
  fitMetricIcon(r, rf);
  lv_obj_set_height(r.name, lineH(rf));
  lv_obj_align(r.name, LV_ALIGN_LEFT_MID, 0, 0);
  showObj(r.name, name);
  if (!name) showObj(r.chip, false);  // its loop must not run unseen
  r.unitFont = name ? &deck_font_14 : &deck_font_12;
  r.valFont = lineH(&deck_font_28) * 3 / 4 <= ch ? &deck_font_28
              : lineH(&deck_font_20) * 3 / 4 <= ch ? &deck_font_20 : &deck_font_14;
  r.valW = cw;
  r.besideName = name;
  r.row = !name ? 0 : wideViz ? 2 : 1;
  if (r.row == 2) {
    lv_obj_set_height(r.viz, d.style == METRIC_BAR ? 6 : ch);
    lv_obj_align(r.viz, LV_ALIGN_LEFT_MID, 0, 0);  // layoutRow places it
  }
  lv_obj_align(row, name ? LV_ALIGN_RIGHT_MID : LV_ALIGN_CENTER, 0, 0);
  fitValue(r);
}

void fitTile(TileRt& r) {
  const int w = lv_obj_get_width(r.obj), h = lv_obj_get_height(r.obj);
  if (w <= 0 || h <= 0 || (w == r.fitW && h == r.fitH)) return;
  r.fitW = w;
  r.fitH = h;
  const int m = LV_MIN(w, h);
  const int pad = m >= 80 ? 9 : m >= 56 ? 7 : 5;
  lv_obj_set_style_pad_all(r.obj, pad, 0);
  const int cw = w - 2 * pad, ch = h - 2 * pad;
  if (r.def->type == TILE_METRIC || (r.def->type == TILE_SENSOR && r.def->style == METRIC_CHART)) fitMetric(r, cw, ch);
  else if (r.def->type == TILE_MEDIA) fitMedia(r, cw, ch);
  else if (r.def->type == TILE_CLOCK) fitClock(r, cw, ch);
  else if (r.def->type == TILE_VIZ) fitViz(r, cw, ch);
  else if (r.def->type == TILE_PRINTER) fitPrinter(r, cw, ch);
  else if (r.def->type == TILE_SENSOR) fitSensor(r, cw, ch);
  else if (r.def->type == TILE_COVER) fitCover(r, cw, ch);
  else if (r.presetBtns[0]) fitPresets(r, cw, ch);
  else if (r.def->type == TILE_WEATHER) fitWeather(r, cw, ch);
  else if (r.def->type == TILE_PHOTO) fitPhoto(r, cw, ch);
  else if (isClimateTile(r)) fitClimate(r, cw, ch);
  else fitButton(r, cw, ch);
  markPageStale(r.page);
}

void fitEvent(lv_event_t* e) {
  const size_t idx = (size_t)(uintptr_t)lv_event_get_user_data(e);
  if (idx < s_tiles.size()) fitTile(s_tiles[idx]);
}

}  // namespace deckui
