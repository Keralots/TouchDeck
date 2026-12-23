// Tweenicons icons on tiles: a tile with "anim" shows a composited image in its
// chip instead of the MDI glyph, and plays the state change on the anim clock.
#include "deck_ui_int.h"
#include "deck_tweenicons.h"
#include <esp_heap_caps.h>

namespace deckui {

using namespace deck;

constexpr uint32_t ANIM_OFF_RGB = 0x97A4B8;  // the Tweenicons "off" grey
constexpr uint32_t ANIM_PULSE_HOLD_MS = 700;  // a button's icon stays in its active pose this long
constexpr uint32_t ANIM_VALUE_MS = 30000;     // a reading animates its icon at most this often
constexpr float ANIM_VALUE_STEP = 0.095f;     // and only for a change of 0.1 or more
constexpr const char* ANIM_FALLING = "-falling";  // the pack's variant of an icon for a dropping reading
constexpr uint32_t ANIM_QUIET_MS = 1500;     // states applied this soon after a build do not animate

struct AnimRt {
  TweenPlayer* player;
  TweenPlayer* other;  // the variant for the other direction, at rest; null = the icon has none
  bool falling;        // player is the falling one
  lv_obj_t* img;
  lv_image_dsc_t dsc;
  uint8_t* buf;
  int px;
  IconMotion motion;  // never MOTION_DEFAULT
  bool active;
  bool asleep;  // off screen and drawn at rest
  uint32_t offRgb, onRgb;
  lv_opa_t opa;
  uint32_t lastMs;
  bool pulse;           // a button without a state: goes back by itself
  uint32_t stamp;       // hash of the last use time, 0 = none seen
  uint32_t pulseEndMs;  // 0 = the way in still plays
  uint32_t bornMs;
  bool settled;         // ANIM_QUIET_MS are over
  float value;          // sensors: the reading changes count from, NAN = none
  int8_t trend;         // where the readings go: 1 up, -1 down, 0 = not known yet
  uint32_t valueMs;     // when one last played, 0 = never
};

// The tile's own mode, else the deck's, else the board's (Tweenicons SPEC 4.1).
static IconMotion motionOf(const TileDef& d) {
  if (d.motion != MOTION_DEFAULT) return d.motion;
  return s_cfg.motion != MOTION_DEFAULT ? s_cfg.motion : ICON_MOTION_BOARD;
}

// Something to draw: a transition, or a loop where loops may run.
static bool moving(const AnimRt* a) {
  return tweenPlaying(a->player) || (a->motion == MOTION_CONTINUOUS && tweenMoving(a->player));
}

static uint32_t rgbOf(lv_color_t c) { return lv_color_to_u32(c) & 0xFFFFFF; }

static void paintAll(AnimRt* a) {
  tweenRender(a->player, a->buf, a->px, a->offRgb, a->onRgb);
  lv_image_cache_drop(&a->dsc);
  lv_obj_invalidate(a->img);
}

// Copies the pixels of next that differ into cur; false when none do. box: where they are.
static bool takeChanges(uint32_t* cur, const uint32_t* next, int px, lv_area_t& box) {
  box = {px, px, -1, -1};
  for (int y = 0; y < px; y++, cur += px, next += px) {
    if (!memcmp(cur, next, px * sizeof(uint32_t))) continue;
    int x0 = 0, x1 = px - 1;
    while (cur[x0] == next[x0]) x0++;
    while (cur[x1] == next[x1]) x1--;
    memcpy(cur + x0, next + x0, (x1 - x0 + 1) * sizeof(uint32_t));
    box.x1 = LV_MIN(box.x1, x0);
    box.x2 = LV_MAX(box.x2, x1);
    if (box.y2 < 0) box.y1 = y;
    box.y2 = y;
  }
  return box.y2 >= 0;
}

// Redraws only what changed: the glass behind the icon costs more than the icon.
static bool paint(AnimRt* a) {
  static uint8_t* next = nullptr;
  if (!next) next = (uint8_t*)heap_caps_malloc(ANIM_MAX_PX * ANIM_MAX_PX * 4, MALLOC_CAP_SPIRAM);
  if (!next) {
    paintAll(a);
    return true;
  }
  tweenRender(a->player, next, a->px, a->offRgb, a->onRgb);
  lv_area_t box;
  if (!takeChanges((uint32_t*)a->buf, (const uint32_t*)next, a->px, box)) return false;
  lv_image_cache_drop(&a->dsc);
  lv_area_t at;
  lv_obj_get_coords(a->img, &at);
  lv_area_move(&box, at.x1, at.y1);
  lv_obj_invalidate_area(a->img, &box);
  return true;
}

// On the shown page and not dropped by the tile's layout.
static bool inView(const TileRt& r) {
  return r.page == sh.active && !r.off && !lv_obj_has_flag(r.chip, LV_OBJ_FLAG_HIDDEN);
}

static void pickColors(const TileRt& r, const IconLook& look, uint32_t& off, uint32_t& on) {
  const TileDef& d = *r.def;
  const bool glass = s_theme == THEME_GLASS && wallBlur();
  off = d.hasIconColor ? d.iconColor : ANIM_OFF_RGB;
  on = d.hasOnIconColor ? d.onIconColor : rgbOf(iconInk(tileAccent(d)));
  if (look.from == ICON_LIGHT) {
    on = look.rgb;
  } else if (look.from == ICON_SENSOR) {
    off = on = rgbOf(iconInk(look.rgb));
  } else if (look.from == ICON_TEXT && !(glass && tileOnOpa(d) < 50)) {
    // On its own accent as the fill (a faint Glass one still shows the accent):
    // the text colour, with the grey parts half way to the fill.
    on = onTextColor(d, glass);
    if (!d.hasIconColor) off = rgbOf(lv_color_mix(lv_color_hex(on), lv_color_hex(tileOnFill(d)), LV_OPA_50));
  }
}

void animCreate(TileRt& r) {
  if (!r.def->anim.length() || !r.chip || !tweenHas(r.def->anim)) return;
  AnimRt* a = (AnimRt*)heap_caps_calloc(1, sizeof(AnimRt), MALLOC_CAP_SPIRAM);
  if (!a) return;
  a->player = tweenCreate(r.def->anim, false, LV_MIN(r.iconPx, ANIM_MAX_PX));
  if (!a->player) {
    heap_caps_free(a);
    return;
  }
  const IconLook look = tileIconLook(r);
  pickColors(r, look, a->offRgb, a->onRgb);
  a->opa = look.opa;
  a->motion = motionOf(*r.def);
  a->bornMs = millis();
  a->value = NAN;
  a->img = lv_image_create(r.chip);
  if (!a->img) {
    animFree(a);
    return;
  }
  lv_obj_remove_flag(a->img, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_set_style_image_opa(a->img, a->opa, 0);
  r.anim = a;
  animFit(r, r.iconPx);
  if (!a->buf) {  // no memory for the image: the glyph stays
    lv_obj_delete(a->img);
    animFree(a);
    r.anim = nullptr;
    return;
  }
  const String falling = r.def->anim + ANIM_FALLING;
  if (r.def->type == TILE_SENSOR && a->motion != MOTION_OFF && !r.def->iconFixed() && tweenHas(falling))
    a->other = tweenCreate(falling, false, a->px);
  if (r.icon) lv_obj_add_flag(r.icon, LV_OBJ_FLAG_HIDDEN);
  if (r.def->iconAlwaysOn && !r.def->entity.length()) animSetActive(r, true, false);
}

void animFit(TileRt& r, int px) {
  AnimRt* a = r.anim;
  if (!a || px <= 0) return;
  px = LV_MIN(px, ANIM_MAX_PX);
  if (px == a->px && a->buf) return;
  uint8_t* buf = (uint8_t*)heap_caps_malloc((size_t)px * px * 4, MALLOC_CAP_SPIRAM);
  if (!buf) return;
  tweenFit(a->player, px);
  if (a->other) tweenFit(a->other, px);
  if (a->buf) lv_image_cache_drop(&a->dsc);
  heap_caps_free(a->buf);
  a->buf = buf;
  a->px = px;
  a->dsc = {};
  a->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  a->dsc.header.cf = LV_COLOR_FORMAT_ARGB8888_PREMULTIPLIED;
  a->dsc.header.w = px;
  a->dsc.header.h = px;
  a->dsc.header.stride = px * 4;
  a->dsc.data_size = (uint32_t)px * px * 4;
  a->dsc.data = buf;
  lv_obj_set_size(a->img, px, px);
  lv_image_set_src(a->img, &a->dsc);
  lv_obj_center(a->img);
  paintAll(a);
}

void animColors(TileRt& r, const IconLook& look) {
  AnimRt* a = r.anim;
  if (!a) return;
  uint32_t off, on;
  pickColors(r, look, off, on);
  if (look.opa != a->opa) {
    a->opa = look.opa;
    lv_obj_set_style_image_opa(a->img, a->opa, 0);
    markPageStale(r.page);
  }
  if (off == a->offRgb && on == a->onRgb) return;
  a->offRgb = off;
  a->onRgb = on;
  paint(a);
  markPageStale(r.page);
}

// Whether the icon of a tile with an entity shows its active state. control: a wish
// still on its way counts already.
bool animHaActive(const TileRt& r, const HaEntity& e, bool control) {
  const TweenHa& ha = tweenHa(r.anim->player);
  const String& entity = r.def->entity;
  const String domain = entityDomain(entity);
  const Wish* w = control ? findWish(entity) : nullptr;
  if (w) {
    if (w->on.active && domain == "lock") return tweenStateActive(ha, domain, w->on.value ? "locked" : "unlocked", "");
    int want = -1;
    if (w->on.active) want = w->on.value != 0;
    else if (w->level.active && levelControlsOn(domain)) want = w->level.value > 0;
    // Turning a thermostat on does not say it heats; its hvac_action will.
    if (want == 0 || (want == 1 && !tweenReadsAttr(ha, domain))) return want == 1;
  }
  return e.known && tweenStateActive(ha, domain, e.state, e.hvacAction);
}

void animSetActive(TileRt& r, bool active, bool seen) {
  AnimRt* a = r.anim;
  if (!a || a->active == active) return;
  a->active = active;
  // A fresh page takes its states without a show; a hidden one has nobody watching.
  const bool animate = seen && a->settled && a->motion != MOTION_OFF && tilesShowing() && inView(r);
  tweenSetActive(a->player, active, animate);
  a->lastMs = 0;
  if (animate && tweenPlaying(a->player)) return;
  paint(a);
  markPageStale(r.page);
}

void animWhen(TileRt& r) {
  const WhenDef& w = r.def->iconWhen;
  HaEntity e;
  if (!r.anim || w.kind != WHEN_ENTITY || !haGetEntity(w.entity, e)) return;
  const bool avail = e.known && e.state != "unavailable" && e.state != "unknown";
  animSetActive(r, avail && (e.state == w.state) != w.negate);
}

void animPulse(TileRt& r) {
  if (!r.anim || r.on || r.def->iconFixed()) return;  // on already: a PC mute or a conversation holds it
  if (r.anim->motion == MOTION_OFF) return;
  r.anim->pulse = true;
  r.anim->pulseEndMs = 0;
  animSetActive(r, true);
}

void animValue(TileRt& r, float value) {
  AnimRt* a = r.anim;
  if (!a) return;
  // The two variants match only at rest: the next reading counts this change too.
  if (a->other && (a->active || tweenPlaying(a->player))) return;
  const bool first = isnan(a->value), down = value < a->value;
  // Turning around takes two steps: a reading that flickers by 0.1 has no direction.
  const bool turn = a->other && a->trend && down != (a->trend < 0);
  if (fabsf(value - a->value) < (turn ? 2 : 1) * ANIM_VALUE_STEP) return;
  a->value = value;
  if (!first) a->trend = down ? -1 : 1;
  const uint32_t now = millis();
  if (first || !a->settled || !tilesShowing() || !inView(r)) return;
  if (a->valueMs && now - a->valueMs < ANIM_VALUE_MS) return;
  if (a->other && down != a->falling) {
    std::swap(a->player, a->other);
    a->falling = down;
  }
  a->valueMs = now | 1;
  animPulse(r);
}

bool animMomentary(const String& domain) {
  return domain == "scene" || domain == "button" || domain == "input_button" || domain == "tag" || domain == "event";
}

void animStamp(TileRt& r, const HaEntity& e) {
  AnimRt* a = r.anim;
  if (!a || !e.known || !e.state.length() || e.state == "unavailable") return;
  if (e.state == "unknown" && a->stamp) return;  // HA starting up; the old time comes back
  uint32_t h = 2166136261u;
  for (const char* c = e.state.c_str(); *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
  h |= 1;
  const bool news = a->stamp && a->stamp != h;
  a->stamp = h;
  if (news && a->settled && tilesShowing() && inView(r)) animPulse(r);
}

void animFollow(TileRt& r, bool on) {
  if (!r.anim || r.def->iconFixed()) return;
  const String& entity = r.def->entity;
  // With an entity its state decides, except where that is only a time (a scene that also shows a PC mute).
  if (!entity.length() || (!r.anim->pulse && animMomentary(entityDomain(entity)))) animSetActive(r, on);
}

void animFree(AnimRt* a) {
  if (!a) return;
  if (a->buf) lv_image_cache_drop(&a->dsc);
  tweenFree(a->player);
  tweenFree(a->other);
  heap_caps_free(a->buf);
  heap_caps_free(a);
}

void animTick() {
  if (!s_animFastDue) return;
  const uint32_t now = s_animMs;
  const bool showing = tilesShowing();
  bool painted = false;
  for (TileRt& r : s_tiles) {
    AnimRt* a = r.anim;
    if (!a) continue;
    if (!a->settled) a->settled = millis() - a->bornMs > ANIM_QUIET_MS;
    if (!inView(r)) {
      if (a->pulse) {
        a->pulse = false;
        animSetActive(r, r.on);
      }
      // Left while moving: the page's swipe image must show the rest pose.
      if (!a->asleep && moving(a)) {
        tweenSettle(a->player);
        paint(a);
        markPageStale(r.page);
      }
      a->asleep = true;
      a->lastMs = 0;
      continue;
    }
    a->asleep = false;
    if (!showing) {  // under a card or a dark screen: holds its frame
      a->lastMs = 0;
      continue;
    }
    if (a->pulse && !tweenPlaying(a->player)) {
      if (!a->pulseEndMs) a->pulseEndMs = (now + ANIM_PULSE_HOLD_MS) | 1;
      if ((int32_t)(now - a->pulseEndMs) >= 0) {
        a->pulse = false;
        animSetActive(r, r.on);  // a state may have come meanwhile
      }
    }
    if (!moving(a)) {
      a->lastMs = 0;
      continue;
    }
    // Loops run for hours: 30 fps costs a third of 60 (measured on the 7B).
    if (!s_animDue && !tweenPlaying(a->player)) continue;
    const uint32_t dt = a->lastMs ? LV_MIN(now - a->lastMs, (uint32_t)100) : 0;
    a->lastMs = now;
    const bool playing = tweenPlaying(a->player);
    if (!tweenAdvance(a->player, dt)) continue;
    painted |= paint(a);
    if (playing && !tweenPlaying(a->player)) markPageStale(r.page);
  }
  if (!painted) return;
  s_sparkPaintMs = millis();
  s_animPainted = true;
}

}  // namespace deckui
