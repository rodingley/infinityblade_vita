/* controls.c -- Infinity Blade's Vita buttons on the game's own touch zones, where they are now.
 *
 * The game (Unreal Engine 3) keeps its touch zones in its MobilePlayerInput object: groups of zones, one group in
 * use at a time (a fight, exploring, a cutscene, a sword clash...), each zone with its spot and size on the
 * screen. The port reads them live, so a button only presses what the game shows now (L and R never press the
 * exploring screen's icons), at the spot and size the game has now (the options' Dodge Button Size). The press is
 * still a finger, so the game behaves exactly as for a real one.
 *
 * Everything here was read from the 1.4.3 executable (armv7) and is checked before use: the two vtable entries
 * hooked must hold the game's own function, or nothing is hooked and the buttons keep their fixed spots. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/system_param.h>

#include "controls.h"
#include "iosloader.h"
#include "menus.h"
#include "touch.h"
#include "ue3.h"

/* -- where things are in the 1.4.3 executable */
#define SYM_CLASS "__ZN18UMobilePlayerInput11StaticClassEv"
#define SYM_CLASS_AT 0x708c18 /* its address in the file: the game's move (slide) is the difference */
#define VT_INPUT 0x925688     /* UMobilePlayerInput's vtable (set by its InternalConstructor, 0x709668) */
#define VT_SWORD 0x932468     /* the game's own PlayerInput class's vtable (the same functions) */
#define SLOT_TOUCH 0x154      /* InputTouch (0x7000c8): every touch the game gets */
#define SLOT_ZONES 0x164      /* ConditionalUpdateInputZones (0x6ffe38): sizes the zones to the screen */
#define FN_TOUCH 0x7000c9
#define FN_ZONES 0x6ffe39

/* UMobilePlayerInput (read from its destructor, 0x70c05c, and its touch code, 0x6fff40 and 0x7000c8) */
#define PI_GROUPS 0x2d0  /* MobileInputGroups: data, count; 24 bytes each: GroupName (FString), AssociatedZones */
#define PI_GROUP 0x2dc   /* CurrentMobileGroup */
#define PI_MENUS 0x32c   /* MobileMenuStack: data, count; the touch code asks index 0 first */
#define PI_VIEW 0x3a8    /* the viewport: X, Y, width, height (floats) */
/* UMobileInputZone (its ActivateZone and DeactivateZone, 0x70257c and 0x7025ec, and the touch test) */
#define Z_STATE 0x3d     /* 0 inactive, 1 activating, 2 active, 3 deactivating */
#define Z_RECT 0x84      /* X, Y, SizeX, SizeY, in the viewport's pixels */
/* UMobileMenuScene and UMobileMenuObject (the touch code, 0x700770, and the scene's object test, 0x702680); the
 * objects' rects (Left, Top, Width, Height at 0x40, on the screen) matched the screenshots in test 48 (the defeat
 * screen's two buttons, the pause menu's bar). Flags: 0x1000 active, 0x2000 hidden. The D-pad: menus.c */
#define S_OBJECTS 0x48
#define O_FLAGS 0x3c
#define O_RECT 0x40
#define O_BUTTON 0x1000 /* in O_FLAGS */

/* the game's InputTouch and ConditionalUpdateInputZones, reached after the hooks below have noted the object */
__attribute__((used)) uintptr_t ib_input_obj, ib_orig_touch, ib_orig_zones;
static uintptr_t vt_input, vt_sword; /* what the object starts with as long as it is there: one of the two hooked */
/* the hooks are bare: they note the object (r0) and jump on with every register as the game left it (r12 is the
 * call's scratch register), so nothing about the game's call changes, and no C runs on the game's 4-byte
 * aligned stack */
__attribute__((naked)) static void hook_touch(void) {
  __asm__ volatile("movw ip, #:lower16:ib_input_obj\n"
                   "movt ip, #:upper16:ib_input_obj\n"
                   "str r0, [ip]\n"
                   "movw ip, #:lower16:ib_orig_touch\n"
                   "movt ip, #:upper16:ib_orig_touch\n"
                   "ldr ip, [ip]\n"
                   "bx ip\n");
}
__attribute__((naked)) static void hook_zones(void) {
  __asm__ volatile("movw ip, #:lower16:ib_input_obj\n"
                   "movt ip, #:upper16:ib_input_obj\n"
                   "str r0, [ip]\n"
                   "movw ip, #:lower16:ib_orig_zones\n"
                   "movt ip, #:upper16:ib_orig_zones\n"
                   "ldr ip, [ip]\n"
                   "bx ip\n");
}

/* the Vita's confirm and back buttons: ✕ and ◯, swapped where the system says ◯ confirms (as in Japan) */
static uint32_t confirm_btn = SCE_CTRL_CROSS, back_btn = SCE_CTRL_CIRCLE;

static int hook_slot(uintptr_t vt, uint32_t slot, uintptr_t fn, void (*mine)(void), uintptr_t *orig) {
  volatile uint32_t *p = (volatile uint32_t *)(vt + slot);
  if (*p != fn) {
    ios_log("[controls] vtable %08x+%x holds %08x, not the game's %08x: left alone", (unsigned)vt, (unsigned)slot,
            (unsigned)*p, (unsigned)fn);
    return 0;
  }
  *orig = fn;
  *p = (uint32_t)(uintptr_t)mine;
  return 1;
}

void ib_controls_install(void) {
  uintptr_t cls = ios_sym(SYM_CLASS);
  if (!cls) {
    ios_log("[controls] %s not found: the buttons keep their fixed spots", SYM_CLASS);
    return;
  }
  uintptr_t slide = (cls & ~1u) - SYM_CLASS_AT;
  vt_input = VT_INPUT + slide, vt_sword = VT_SWORD + slide;
  int n = 0;
  n += hook_slot(VT_INPUT + slide, SLOT_TOUCH, FN_TOUCH + slide, hook_touch, &ib_orig_touch);
  n += hook_slot(VT_SWORD + slide, SLOT_TOUCH, FN_TOUCH + slide, hook_touch, &ib_orig_touch);
  n += hook_slot(VT_INPUT + slide, SLOT_ZONES, FN_ZONES + slide, hook_zones, &ib_orig_zones);
  n += hook_slot(VT_SWORD + slide, SLOT_ZONES, FN_ZONES + slide, hook_zones, &ib_orig_zones);
  ios_log("[controls] %d of 4 hooks on the game's touch input (slide %08x)", n, (unsigned)slide);
  ue_install(slide);
  ib_achievements_install(slide);
  ib_render_thread_install(slide);
  int enter = SCE_SYSTEM_PARAM_ENTER_BUTTON_CROSS;
  if (sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &enter) >= 0 &&
      enter == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE)
    confirm_btn = SCE_CTRL_CIRCLE, back_btn = SCE_CTRL_CROSS;
  ios_log("[controls] menus: %s confirms, %s goes back", confirm_btn == SCE_CTRL_CROSS ? "cross" : "circle",
          back_btn == SCE_CTRL_CROSS ? "cross" : "circle");
}

/* -- reading the game's objects (on the main thread, while the game's thread runs: ue3.h) */
#define ok ue_ok
#define rd ue_rd
#define rdf ue_rdf
#define fstr ue_str

/* -- the game's groups of zones and their zones, in the order its settings list them (IPhone-SwordGame.ini,
 * SwordGame.SwordGame RequiredMobileInputConfigs, 1.4.3) */
enum {
  Z_NONE,
  Z_PAUSE,
  Z_CHOICE,
  Z_BOSSINFO,
  Z_SKIP,
  Z_LOOK,
  Z_SUPER_SWIPE,
  Z_SUPER,
  Z_MAGIC_SWIPE,
  Z_MAGIC,
  Z_BLOCK,
  Z_DODGE_L,
  Z_DODGE_R,
  Z_TAP_L,
  Z_TAP_R,
  Z_HOLD,
  Z_BSUPER_SWIPE,
  Z_BSUPER,
  Z_BSPECIAL_SWIPE,
  Z_BSPECIAL,
  Z_BSLIDER,
  Z_BSWIPE,
  Z_BTAP,
  Z_CLASH,
  Z_MAGICZONE,
  Z_GESTURE,
  Z_KINDS
};
static const char *const kind_name[Z_KINDS] = {
    "?", "PauseGameZone", "ChoiceZone", "BossInfoZone", "SkipMatineeZone", "LookZone", "SwordSuperMoveSwipe",
    "SwordSuperMoveRender", "SwordCastMagicSwipe", "SwordCastMagicRender", "SwordShieldBlock", "SwordDodgeLeft",
    "SwordDodgeRight", "LeftSwipeTapZone", "RightSwipeTapZone", "CenterSwipeHoldZone", "SwordBossSuperMoveSwipe",
    "SwordBossSuperMoveRender", "SwordBossSpecialAttackSwipe", "SwordBossSpecialAttackRender", "BossAttackSlider",
    "BossSwipeZone", "BossHudTap", "SwordClashMashTap", "MagicZone", "GestureTest"};
static const struct {
  const char *name;
  uint8_t zone[12]; /* ends with Z_NONE */
} groups[] = {
    {"PathChoiceMode", {Z_PAUSE, Z_CHOICE}},
    {"BossChoiceMode", {Z_PAUSE, Z_BOSSINFO, Z_CHOICE}},
    {"CinematicMode", {Z_PAUSE, Z_SKIP, Z_LOOK}},
    {"HeroBattleHud",
     {Z_PAUSE, Z_SUPER_SWIPE, Z_SUPER, Z_MAGIC_SWIPE, Z_MAGIC, Z_BLOCK, Z_DODGE_L, Z_DODGE_R, Z_TAP_L, Z_TAP_R, Z_HOLD}},
    {"BossBattleHud", {Z_PAUSE, Z_BSUPER_SWIPE, Z_BSUPER, Z_BSPECIAL_SWIPE, Z_BSPECIAL, Z_BSLIDER, Z_BSWIPE}},
    {"BossRecoveryHud", {Z_PAUSE, Z_BSUPER_SWIPE, Z_BSUPER, Z_BSPECIAL_SWIPE, Z_BSPECIAL, Z_BSLIDER, Z_BTAP}},
    {"HideBattleHud", {Z_PAUSE, Z_BLOCK, Z_DODGE_L, Z_DODGE_R, Z_TAP_L, Z_TAP_R, Z_HOLD}},
    {"ClashModeHud", {Z_PAUSE, Z_CLASH}},
    {"CastMagicHud", {Z_PAUSE, Z_MAGICZONE}},
    {"GestureTestHud", {Z_PAUSE, Z_GESTURE}},
    {"PauseBattleHud", {Z_NONE}},
};
#define N_GROUPS ((int)(sizeof(groups) / sizeof(groups[0])))

/* what the game uses now: refreshed at each poll */
static struct {
  int known;            /* 0: no input object yet; 1: a group of ours; -1: a group not in the table (or its zones
                           don't match it) */
  uintptr_t zone[Z_KINDS];
  float vx, vy;         /* the viewport's corner on the screen */
  int paused;           /* the game's pause (PauseBattleHud: no zones) */
  uintptr_t top;        /* the menu scene on top, or 0 */
  uintptr_t resume;     /* on the pause menu: the game under its bar, a tap there carries on */
  uintptr_t curl;       /* the page curl at the bottom right (back, or on to the next page) */
  int plays;            /* a cutscene or a fight (nothing to press may be fine) */
  int choosing;         /* the player picks where to go or whom to fight */
} now;


static void zone_spot(uintptr_t z, float *x, float *y) {
  *x = now.vx + rdf(z + Z_RECT) + rdf(z + Z_RECT + 8) / 2;
  *y = now.vy + rdf(z + Z_RECT + 4) + rdf(z + Z_RECT + 12) / 2;
}

static void log_group(const char *name, int g, uintptr_t zones, int nz) {
  static int lines;
  if (lines++ >= 80)
    return;
  ios_log("[controls] the game's controls now: %s (%d zones)%s", name, nz,
          g < 0 ? ", not one the port knows: fixed spots" : "");
  for (int i = 0; i < nz && i < 16; i++) {
    uintptr_t z = rd(zones + 4 * i);
    if (!ok(z))
      continue;
    ios_log("[controls]   %s: %.0f,%.0f %.0fx%.0f, state %d", g >= 0 ? kind_name[groups[g].zone[i]] : "zone",
            (double)rdf(z + Z_RECT), (double)rdf(z + Z_RECT + 4), (double)rdf(z + Z_RECT + 8),
            (double)rdf(z + Z_RECT + 12), (int)ue_rd8(z + Z_STATE));
  }
}

/* the top menu scene's buttons the port presses itself: the pause menu's "carry on" area (the game under the
 * bar: one button the screen's width, from below the bar down) and the page curl at the bottom right (103x90 at
 * 857,454 on every page that has one, test 48) */
static void read_menus(uintptr_t pi) {
  uintptr_t menus = rd(pi + PI_MENUS);
  int n = (int)rd(pi + PI_MENUS + 4);
  if (n <= 0 || n > 16 || !ok(menus) || !ok(rd(menus)))
    return;
  uintptr_t sc = rd(menus);
  /* with a tutorial's words up the sticks and buttons work what is under them: the fight (test 54), or the skill points
   * it tells the player to spend (test 56) */
  if (ib_menus_words(sc)) {
    sc = n > 1 ? rd(menus + 4) : 0;
    if (!ok(sc))
      return;
  }
  uintptr_t od = rd(sc + S_OBJECTS);
  int on = (int)rd(sc + S_OBJECTS + 4);
  now.top = sc;
  if (on <= 0 || on > 64 || !ok(od))
    return;
  for (int o = 0; o < on; o++) {
    uintptr_t ob = rd(od + 4 * o);
    if (!ok(ob) || !(rd(ob + O_FLAGS) & O_BUTTON))
      continue;
    float l = rdf(ob + O_RECT), t = rdf(ob + O_RECT + 4), w = rdf(ob + O_RECT + 8), h = rdf(ob + O_RECT + 12);
    if (l >= 960 || t >= 544 || l + w <= 0)
      continue; /* off the screen */
    if (w >= 900 && t >= 100 && t < 250 && h >= 300)
      now.resume = ob;
    else if (l >= 820 && t >= 420 && w >= 80 && w <= 130 && h >= 70 && h <= 110)
      now.curl = ob;
  }
}

static void obj_spot(uintptr_t ob, float *x, float *y) {
  float l = rdf(ob + O_RECT), t = rdf(ob + O_RECT + 4), w = rdf(ob + O_RECT + 8), h = rdf(ob + O_RECT + 12);
  *x = l + w / 2, *y = t + h / 2;
}

/* the pause menu's carry on: low in the game's picture, under its middle button (Restart Battle, 306-377) and
 * above the icons along the bottom (from 476) */
static int press_resume(float *x, float *y) {
  if (!now.resume)
    return 0;
  float l = rdf(now.resume + O_RECT), w = rdf(now.resume + O_RECT + 8);
  *x = l + w / 2, *y = 436;
  return 1;
}

static uint32_t pad_was, pad_now; /* the buttons at the last touch poll and this one */
void ib_controls_poll(void) {
  ib_render_thread_poll();
  uintptr_t pi = ib_input_obj;
  SceCtrlData pad;
  pad_was = pad_now;
  if (sceCtrlPeekBufferPositive(0, &pad, 1) > 0)
    pad_now = pad.buttons;
  memset(&now, 0, sizeof(now));
  /* while a picture is over the game (it is loading) no button presses anything of the game's, and its objects come and
   * go; an object that is gone no longer starts with its functions' table */
  int gone = !ok(pi) || (rd(pi) != vt_input && rd(pi) != vt_sword);
  static int was_gone, lines;
  if (gone != was_gone && pi && lines < 60)
    lines++, ios_log("[controls] the game's touch input is %s", gone ? "gone" : "there");
  was_gone = gone;
  if (gone || ios_startup_showing()) {
    ib_menus_poll(0, 0, 0, 0, 1);
    return;
  }
  static uintptr_t said_pi;
  if (pi != said_pi) {
    said_pi = pi;
    ios_log("[controls] the game's touch input found (%08x), viewport %.0f,%.0f %.0fx%.0f", (unsigned)pi,
            (double)rdf(pi + PI_VIEW), (double)rdf(pi + PI_VIEW + 4), (double)rdf(pi + PI_VIEW + 8),
            (double)rdf(pi + PI_VIEW + 12));
  }
  now.vx = rdf(pi + PI_VIEW), now.vy = rdf(pi + PI_VIEW + 4);
  read_menus(pi);
  ib_menus_poll(now.top, rd(pi + PI_MENUS), now.top ? (int)rd(pi + PI_MENUS + 4) : 0, now.curl, ios_startup_showing());
  now.known = -1;
  uintptr_t gd = rd(pi + PI_GROUPS);
  int ng = (int)rd(pi + PI_GROUPS + 4), cur = (int)rd(pi + PI_GROUP);
  if (!ok(gd) || ng <= 0 || ng > 64 || cur < 0 || cur >= ng)
    return;
  uintptr_t grp = gd + 24 * (uintptr_t)cur, zones = rd(grp + 12);
  int nz = (int)rd(grp + 16);
  if (nz < 0 || nz > 32 || (nz && !ok(zones)))
    return;
  char name[64];
  fstr(grp, name, sizeof(name));
  int g = -1;
  for (int i = 0; i < N_GROUPS && g < 0; i++)
    if (!strcmp(name, groups[i].name)) {
      int k = 0;
      while (k < 12 && groups[i].zone[k])
        k++;
      g = k == nz ? i : -1; /* the zones must be the ones the settings list, in their order */
    }
  static uintptr_t last_grp;
  static int last_nz = -1;
  if (grp != last_grp || nz != last_nz) {
    last_grp = grp, last_nz = nz;
    log_group(name, g, zones, nz);
  }
  if (g < 0) {
    ib_touch_poll(pi);
    return;
  }
  now.known = 1;
  now.paused = groups[g].zone[0] == Z_NONE;
  now.plays = !now.paused && groups[g].zone[1] != Z_CHOICE && groups[g].zone[1] != Z_BOSSINFO;
  for (int i = 0; i < nz; i++) {
    uintptr_t z = rd(zones + 4 * i);
    if (ok(z))
      now.zone[groups[g].zone[i]] = z;
  }
  /* the enemy's and the player's own info stay up over the choice, which goes on under them */
  now.choosing = now.zone[Z_CHOICE] && (!now.top || ib_menus_is("SwordBossInfoPopupScene") ||
                                        ib_menus_is("SwordPlayerInfoPopupScene"));
  ib_touch_poll(pi);
}

static int press(int kind, float *x, float *y) {
  if (!now.zone[kind])
    return 0;
  zone_spot(now.zone[kind], x, y);
  return 1;
}

/* the left stick slashes in a fight and draws spells, and nowhere else (elsewhere its swipe dragged the view round;
 * in the menus it moves the choice, as the D-pad does); the right stick looks around */
int ib_sticks_rest(void) {
  if (ib_menus_bloodline())
    return IOS_LEFT_STICK | IOS_RIGHT_STICK;
  if (now.top && !now.choosing)
    return IOS_LEFT_STICK;
  if (now.known <= 0)
    return 0;
  return now.zone[Z_HOLD] || now.zone[Z_BSWIPE] || now.zone[Z_MAGICZONE] || now.zone[Z_GESTURE] ? 0 : IOS_LEFT_STICK;
}

/* a spot found when the button goes down stays its finger's until it is let go: what it pressed goes at once, and
 * a finger that then moved elsewhere would be a swipe */
static struct {
  uint32_t button;
  float x, y;
  uint64_t t; /* when it was last asked for: asked at every touch poll while held */
} hold[4];
static int held_spot(uint32_t button, float *x, float *y) {
  uint64_t t = sceKernelGetProcessTimeWide();
  for (int i = 0; i < 4; i++)
    if (hold[i].button == button && t - hold[i].t < 100000) {
      hold[i].t = t, *x = hold[i].x, *y = hold[i].y;
      return 1;
    }
  return 0;
}
/* 1 when the button wasn't held at the last touch poll */
static int new_press(uint32_t button) {
  static uint64_t asked[32];
  uint64_t t = sceKernelGetProcessTimeWide(), was = asked[__builtin_ctz(button)];
  asked[__builtin_ctz(button)] = t;
  return t - was > 100000;
}
static int hold_spot(uint32_t button, float x, float y) {
  int k = 0;
  for (int i = 0; i < 4; i++)
    if (hold[i].button == button || hold[i].t < hold[k].t)
      k = i;
  hold[k].button = button, hold[k].x = x, hold[k].y = y, hold[k].t = sceKernelGetProcessTimeWide();
  return 1;
}

int ib_button_spot(uint32_t button, float *x, float *y) {
  if (ios_startup_showing()) { /* the start-up picture: START presses its ▶ (the game's Start.png,
                                  StartButtonView), as on Sony's title screens; nothing else does */
    if (button != SCE_CTRL_START)
      return 0;
    *x = 851, *y = 447;
    return 1;
  }
  if (held_spot(button, x, y))
    return 1;
  /* "Start Bloodline 2" inside the game: a finger anywhere in its middle starts it, and START alone gets one there, as
   * on the title screen */
  if (ib_menus_bloodline()) {
    if (button != SCE_CTRL_START || !(pad_now & ~pad_was & SCE_CTRL_START)) /* one held since before it came up waits */
      return 0;
    *x = 480, *y = 272;
    return hold_spot(button, *x, *y);
  }
  int fresh = new_press(button); /* what shows for a moment, or is looked for, only at the press itself: a block held
                                    when a weak spot appears stays a block */
  /* in a fight, the weak spot that shows on the enemy for a moment (touch.c); on the way, ✕ stays a tap on the
   * middle: the player looks at a circle with the right stick and presses */
  if (button == SCE_CTRL_CROSS && fresh && now.known > 0 && !now.top && !now.zone[Z_CLASH] && !now.zone[Z_CHOICE] &&
      ib_touch_circle(x, y))
    return hold_spot(button, *x, *y);
  /* back closes the enemy's info, as its own button does */
  if (button == back_btn && fresh && ib_menus_is("SwordBossInfoPopupScene") && press(Z_BOSSINFO, x, y))
    return hold_spot(button, *x, *y);
  /* the menus: confirm (✕) presses the highlighted button (menus.c), or on a page with nothing to choose turns its
   * curl; back (◯) turns the page curl, or on the pause menu carries on; START on the pause menu carries on
   * (pressed again, as Sony's games close their pause menus) */
  if (button == confirm_btn) {
    int c = ib_menus_confirm(x, y);
    if (c)
      return c > 0;
    if (now.top && now.curl) {
      obj_spot(now.curl, x, y);
      return 1;
    }
  }
  if (now.top) {
    if (button == back_btn)
      return now.curl ? (obj_spot(now.curl, x, y), 1) : press_resume(x, y);
    if (button == SCE_CTRL_START && now.paused)
      return press_resume(x, y) && hold_spot(button, *x, *y);
  }
  if (button == back_btn && back_btn == SCE_CTRL_CIRCLE)
    return 0; /* ◯ is for the menus only */
  if (now.known <= 0) /* the game's zones not read yet, or a group the port doesn't know: the fixed spots, as
                         before (✕ the middle, START the pause button); L, R, □ and △ press nothing, so they never
                         press the icons of the exploring screen */
    return button == SCE_CTRL_CROSS || button == SCE_CTRL_START;
  switch (button) {
  case SCE_CTRL_CROSS: /* a clash's mash, the boss's recovery tap; in a fight the shield, which blocks at once and for a
                          moment at least, as a finger on it does: the middle, used before, blocks only once held for
                          0.15 s (PreBlockCenter), so quick presses did nothing (test 57); else the middle (continue,
                          aim) */
    if (press(Z_CLASH, x, y) || press(Z_BTAP, x, y))
      return 1;
    if (fresh && now.zone[Z_SUPER] && press(Z_BLOCK, x, y))
      return hold_spot(button, *x, *y);
    return 1;
  case SCE_CTRL_START: /* the pause button; held, it stays there: the pause menu closing or opening under it doesn't move
                          the finger on to the other's button (test 54: the arena's pause menu came straight back) */
    return press(Z_PAUSE, x, y) && hold_spot(button, *x, *y);
  case SCE_CTRL_LTRIGGER:
    return press(Z_DODGE_L, x, y);
  case SCE_CTRL_RTRIGGER: /* dodges right in a fight, fast-forwards a cutscene */
    return press(Z_DODGE_R, x, y) || press(Z_SKIP, x, y);
  case SCE_CTRL_SQUARE:
    /* the super move; with the health potion on the screen, drinks it; else picks up the gold, potion or treasure in
     * view */
    if (press(Z_SUPER, x, y) || press(Z_BSUPER, x, y))
      return 1;
    return fresh && (ib_menus_heal(x, y) || ((!now.top || now.choosing) && ib_touch_treasure(x, y))) && hold_spot(button, *x, *y);
  case SCE_CTRL_TRIANGLE:
    /* magic; before a fight, what is known of the enemy (again: closes it) */
    if (press(Z_MAGIC, x, y) || press(Z_BSPECIAL, x, y))
      return 1;
    return fresh && press(Z_BOSSINFO, x, y) && hold_spot(button, *x, *y);
  }
  return 0;
}

/* the spell's drawing area (CastMagicHud's MagicZone, the whole screen in 1.4.3): the left stick draws the symbol
 * there, as a finger would (the stick that slashes draws, as no slashing happens while casting) */
int ib_draw_area(float *x, float *y, float *w, float *h) {
  uintptr_t z = now.zone[Z_MAGICZONE];
  if (!z)
    return 0;
  *x = now.vx + rdf(z + Z_RECT), *y = now.vy + rdf(z + Z_RECT + 4);
  *w = rdf(z + Z_RECT + 8), *h = rdf(z + Z_RECT + 12);
  return *w > 40 && *h > 40;
}

int ib_pause_spot(float *x, float *y) {
  if (now.known == 0)
    return 0; /* nothing read yet: nothing to pause */
  if (now.known < 0)
    return 1; /* a group the port doesn't know: the fixed spot */
  return press(Z_PAUSE, x, y);
}

int ib_paused(void) { return now.known > 0 && now.paused; }
int ib_busy(void) { return now.known > 0 && now.plays && !now.top; }
