// Statecons icons on tiles: a tile with "anim" shows a composited image in its
// chip instead of the MDI glyph, and plays the state change on the anim clock.
#include "deck_ui_int.h"
#include "deck_statecons.h"
#include <esp_heap_caps.h>

namespace deckui {

using namespace deck;

constexpr uint32_t ANIM_OFF_RGB = 0x97A4B8;  // the Statecons "off" grey
constexpr uint32_t ANIM_PULSE_HOLD_MS = 700;  // a button's icon stays in its active pose this long
constexpr uint32_t ANIM_VALUE_MS = 30000;     // a reading animates its icon at most this often
constexpr float ANIM_VALUE_STEP = 0.095f;     // and only for a change of 0.1 or more
constexpr uint32_t ANIM_QUIET_MS = 1500;     // states applied this soon after a build do not animate

struct AnimRt {
  SconsPlayer* player;
  lv_obj_t* img;
  lv_image_dsc_t dsc;
  uint8_t* buf;
  int px;
  bool active;
  bool asleep;  // off screen and drawn at rest
  uint32_t offRgb, onRgb;
  lv_opa_t opa;
  uint32_t lastMs;
  bool pulse;           // a button without a state: goes back by itself
  uint32_t pulseEndMs;  // 0 = the way in still plays
  uint32_t bornMs;
  bool settled;         // ANIM_QUIET_MS are over
  float value;          // sensors: the reading last taken, NAN = none
  uint32_t valueMs;     // when one last played, 0 = never
};

static uint32_t rgbOf(lv_color_t c) { return lv_color_to_u32(c) & 0xFFFFFF; }

static void paint(AnimRt* a) {
  sconsRender(a->player, a->buf, a->px, a->offRgb, a->onRgb);
  lv_image_cache_drop(&a->dsc);
  lv_obj_invalidate(a->img);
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
  if (!r.def->anim.length() || !r.chip || !sconsHas(r.def->anim)) return;
  AnimRt* a = (AnimRt*)heap_caps_calloc(1, sizeof(AnimRt), MALLOC_CAP_SPIRAM);
  if (!a) return;
  a->player = sconsCreate(r.def->anim, false);
  if (!a->player) {
    heap_caps_free(a);
    return;
  }
  const IconLook look = tileIconLook(r);
  pickColors(r, look, a->offRgb, a->onRgb);
  a->opa = look.opa;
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
  if (r.icon) lv_obj_add_flag(r.icon, LV_OBJ_FLAG_HIDDEN);
}

void animFit(TileRt& r, int px) {
  AnimRt* a = r.anim;
  if (!a || px <= 0) return;
  px = LV_MIN(px, ANIM_MAX_PX);
  if (px == a->px && a->buf) return;
  uint8_t* buf = (uint8_t*)heap_caps_malloc((size_t)px * px * 4, MALLOC_CAP_SPIRAM);
  if (!buf) return;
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
  paint(a);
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
  const SconsHa& ha = sconsHa(r.anim->player);
  const String& entity = r.def->entity;
  const String domain = entityDomain(entity);
  const Wish* w = control ? findWish(entity) : nullptr;
  if (w) {
    if (w->on.active && domain == "lock") return sconsStateActive(ha, domain, w->on.value ? "locked" : "unlocked", "");
    int want = -1;
    if (w->on.active) want = w->on.value != 0;
    else if (w->level.active && levelControlsOn(domain)) want = w->level.value > 0;
    // Turning a thermostat on does not say it heats; its hvac_action will.
    if (want == 0 || (want == 1 && !sconsReadsAttr(ha, domain))) return want == 1;
  }
  return e.known && sconsStateActive(ha, domain, e.state, e.hvacAction);
}

void animSetActive(TileRt& r, bool active, bool seen) {
  AnimRt* a = r.anim;
  if (!a || a->active == active) return;
  a->active = active;
  // A fresh page takes its states without a show; a hidden one has nobody watching.
  const bool animate = seen && a->settled && tilesShowing() && inView(r);
  sconsSetActive(a->player, active, animate);
  a->lastMs = 0;
  if (animate && sconsPlaying(a->player)) return;
  paint(a);
  markPageStale(r.page);
}

void animPulse(TileRt& r) {
  if (!r.anim || r.on) return;  // on already: a PC mute or a conversation holds it
  r.anim->pulse = true;
  r.anim->pulseEndMs = 0;
  animSetActive(r, true);
}

void animValue(TileRt& r, float value) {
  AnimRt* a = r.anim;
  if (!a || fabsf(value - a->value) < ANIM_VALUE_STEP) return;
  const bool first = isnan(a->value);
  a->value = value;
  const uint32_t now = millis();
  if (first || !a->settled || !tilesShowing() || !inView(r)) return;
  if (a->valueMs && now - a->valueMs < ANIM_VALUE_MS) return;
  a->valueMs = now | 1;
  animPulse(r);
}

void animFree(AnimRt* a) {
  if (!a) return;
  if (a->buf) lv_image_cache_drop(&a->dsc);
  sconsFree(a->player);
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
      if (!a->asleep && sconsMoving(a->player)) {
        sconsSettle(a->player);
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
    if (a->pulse && !sconsPlaying(a->player)) {
      if (!a->pulseEndMs) a->pulseEndMs = (now + ANIM_PULSE_HOLD_MS) | 1;
      if ((int32_t)(now - a->pulseEndMs) >= 0) {
        a->pulse = false;
        animSetActive(r, r.on);  // a state may have come meanwhile
      }
    }
    // Loops run for hours: 30 fps costs a third of 60 (measured on the 7B).
    if (!s_animDue && !sconsPlaying(a->player)) continue;
    const uint32_t dt = a->lastMs ? LV_MIN(now - a->lastMs, (uint32_t)100) : 0;
    a->lastMs = now;
    const bool playing = sconsPlaying(a->player);
    if (!sconsAdvance(a->player, dt)) continue;
    paint(a);
    painted = true;
    if (playing && !sconsPlaying(a->player)) markPageStale(r.page);
  }
  if (!painted) return;
  s_sparkPaintMs = millis();
  s_animPainted = true;
}

}  // namespace deckui
