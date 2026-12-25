/* menus.c -- Infinity Blade's menus with the buttons, as Sony's games have them: the D-pad moves a highlight, confirm
 * presses what it is on. Read live from the game's own menu objects (classes and properties by name, ue3.h), and
 * pressed with a finger, so the game does exactly what it does for a tap.
 *
 *  - Menus of buttons: left and right stay in the row, up and down go to the nearest one. The highlight shows from
 *    the start on the harmless or usual choice, and a menu seen again has it where it was. A finger puts it out, and the
 *    next button or stick used brings it back on what was touched last.
 *    Its words turn orange, or it is drawn a little larger.
 *  - The options and the save slots: up and down move the list (the row at the top is the one in use), confirm
 *    presses its button or tick, left and right move its slider.
 *  - The store and the inventory: up and down choose the item (the list slides there, scroll_row), left and right the
 *    button, L and R the kind of item.
 *  - The arena's shop: up and down choose the item to upgrade, as do L and R (its kinds of item); left and right go
 *    round the buttons and the lists' arrows, and on the upgrades' arrows up and down choose among those.
 *  - The results after a fight: confirm turns the page, until the D-pad is used. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>

#include "iosloader.h"
#include "menus.h"
#include "ue3.h"

/* UMobileMenuScene: MenuObjects at 0x48, place at 0x60; UMobileMenuObject: flags at 0x3c, place at 0x40, Tag at 0x68,
 * Opacity at 0x78, RelativeTo at 0x8c (controls.c says how they were read; the class is 0x90 bytes) */
#define S_OBJECTS 0x48
#define S_RECT 0x60
#define O_FLAGS 0x3c
#define O_RECT 0x40
#define O_TAG 0x68
#define O_OPACITY 0x78
#define O_RELATIVE 0x8c
#define ACTIVE 0x1000
#define HIDDEN 0x2000

void ib_menus_rect(uintptr_t ob, uintptr_t scene, float r[4]) {
  r[0] = ue_rdf(scene + S_RECT), r[1] = ue_rdf(scene + S_RECT + 4);
  r[2] = ue_rdf(ob + O_RECT + 8), r[3] = ue_rdf(ob + O_RECT + 12);
  for (int i = 0; i < 8 && ue_ok(ob); i++, ob = ue_rd(ob + O_RELATIVE))
    r[0] += ue_rdf(ob + O_RECT), r[1] += ue_rdf(ob + O_RECT + 4);
}

/* -- taps of the port's own, one after another: down for 3 polls, up for 3 */
static struct {
  float x, y;
} queue[4];
static int queued, tap_step;
static void tap(float x, float y) {
  if (queued < 4 && x >= 0 && x < 960 && y >= 0 && y < 544)
    queue[queued].x = x, queue[queued].y = y, queued++;
}
static int held_finger(float *x, float *y);
int ib_menus_tap(float *x, float *y) {
  if (held_finger(x, y))
    return 1;
  if (!queued)
    return 0;
  int down = tap_step < 3;
  *x = queue[0].x, *y = queue[0].y;
  if (++tap_step >= 6) {
    tap_step = 0;
    memmove(queue, queue + 1, sizeof(queue[0]) * 3);
    queued--;
  }
  return down;
}

/* -- the menu on top now */
#define MAX_BTNS 40
typedef struct {
  uintptr_t ob;
  float r[4];
  char tag[32];
  int off; /* EQUIP, UPGRADE or BUY with nothing to do now: it keeps the highlight, but isn't pressed */
} btn;
enum { BUTTONS, OPTIONS, ITEMS };
static struct {
  uintptr_t scene, curl;
  int kind;
  uintptr_t list; /* the options', save slots' or items' list */
  uintptr_t bar;  /* the items' kinds */
  int results;    /* the results of a fight */
  int shop;       /* the arena's shop: two lists, each with two arrows */
  float arrow[4][2]; /* the middles of the ones there now, 0 for none */
  int n;
  btn b[MAX_BTNS];
  char cls[40];
} m;
static uintptr_t focus;      /* the highlighted button */
static float focus_r[4];     /* ... and where it was */
static int dpad_used;        /* since this menu opened */
static int chosen;           /* the highlight is where the player put it, not where the port started it */
static int by_touch;         /* a finger was the last thing used: nothing is highlighted until a button or a stick is
                                (with both showing, the menus were confusing) */
static uintptr_t stack[16];  /* every open menu */
static int n_stack;

/* where the highlight was in the menus under this one */
static struct {
  uintptr_t scene, focus;
} seen[8];

static int is_open(uintptr_t scene) {
  for (int i = 0; i < n_stack; i++)
    if (stack[i] == scene)
      return 1;
  return 0;
}
static int objects(uintptr_t scene, uintptr_t *data) {
  int n = (int)ue_rd(scene + S_OBJECTS + 4);
  *data = ue_rd(scene + S_OBJECTS);
  return ue_ok(*data) && n > 0 && n <= 64 ? n : 0;
}

/* never highlighted: they have a button of their own (the page curl: back; the pause menu's game: START), lead
 * nowhere, or belong to the lists */
static const char *const skip[] = {"BackBttn", "Pause_ResumeClick", "TouchProtect", "ScrollUp", "ScrollDown",
                                   "HealBttn", "StartGameBttn", "WholeScreenBttn", NULL};
/* where the highlight starts: the first of these that shows */
static const char *const first[] = {"No", "Ok", "OK", "NextBttn", "Pause_InventoryBttn", "Pause_OptionsBttn", "GameMode_SP", "ReplayBattle",
                                    "NextBloodline", "StartBttn", "EquipButton", "BuyButton", "AcceptStatsUpgrade", "HealthLevelBttn", "OpenItemsScreenBttn",
                                    "ContinueBttn", "MpReadyBttn", NULL};
static int in(const char *const *t, const char *s) {
  for (int i = 0; t[i]; i++)
    if (!strcmp(t[i], s))
      return i + 1;
  return 0;
}

/* the arena's menu without INFO: its four pages are all about multiplayer, which the port hasn't. The red X
 * under it comes to the middle of its place, level with SURVIVAL */
static void arena_menu(uintptr_t top, uintptr_t od, int on) {
  uintptr_t info = 0, back = 0, single = 0;
  for (int i = 0; i < on; i++) {
    uintptr_t ob = ue_rd(od + 4 * i);
    char tag[32];
    if (!ue_ok(ob))
      continue;
    ue_str(ob + O_TAG, tag, sizeof(tag));
    if (!strcmp(tag, "GameMode_Info"))
      info = ob;
    else if (!strcmp(tag, "GameMode_Back"))
      back = ob;
    else if (!strcmp(tag, "GameMode_SP"))
      single = ob;
  }
  if (!info || !back || !single)
    return;
  uint32_t f = ue_rd(info + O_FLAGS);
  if ((f & ACTIVE) || !(f & HIDDEN))
    ue_wr(info + O_FLAGS, (f & ~ACTIVE) | HIDDEN);
  float b[4], s[4];
  ib_menus_rect(back, top, b);
  ib_menus_rect(single, top, s);
  float d = s[1] + s[3] / 2 - (b[1] + b[3] / 2);
  if (fabsf(d) > 0.5f && fabsf(d) < 100)
    ue_wrf(back + O_RECT + 4, ue_rdf(back + O_RECT + 4) + d);
}

static const char *const arrows[] = {"EquipUp", "EquipDown", "UpgradeUp", "UpgradeDown", NULL};
static void read_menu(uintptr_t top, uintptr_t curl) {
  memset(&m, 0, sizeof(m));
  if (!ue_ok(top))
    return;
  m.scene = top, m.curl = curl;
  ue_class(top, m.cls, sizeof(m.cls));
  if (!strcmp(m.cls, "SwordTitleMenuScene"))
    return; /* one thing to do: controls.c gives it to confirm alone */
  m.shop = ue_is(top, "SwordMpEquipScene");
  uintptr_t od;
  int on = objects(top, &od);
  if (!strcmp(m.cls, "SwordPauseMenuScene"))
    arena_menu(top, od, on);
  for (int i = 0; i < on; i++) {
    uintptr_t ob = ue_rd(od + 4 * i);
    if (!ue_ok(ob))
      continue;
    char tag[32];
    ue_str(ob + O_TAG, tag, sizeof(tag));
    m.results |= !strcmp(tag, "RenderVictoryBar");
    if (ue_is(ob, "SwordOptionBaseList"))
      m.kind = OPTIONS, m.list = ob;
    else if (!m.shop && ue_is(ob, "SwordInventoryItemList"))
      m.kind = ITEMS, m.list = m.list ? m.list : ob;
    if (!m.shop && !m.bar && ue_is(ob, "SwordInventoryItemFilterBar"))
      m.bar = ob;
    uint32_t f = ue_rd(ob + O_FLAGS);
    /* on an item worn already (its button is a tick), or one that costs too much, EQUIP, UPGRADE and BUY are off: the
     * highlight stays there all the same. Left out, it went where it couldn't be seen, or to READY, where one more
     * press started the fight (test 55) */
    int off = !(f & ACTIVE) && (!strcmp(tag, "EquipButton") || !strcmp(tag, "BuyButton"));
    if ((!(f & ACTIVE) && !off) || (f & HIDDEN) || in(skip, tag) || m.n >= MAX_BTNS)
      continue;
    if (ue_is(ob, "SwordBattleResultsBttnXpBar")) { /* an item's bar in the results opens the item, once it is full */
      int at = ue_prop(ob, "Stage");
      if (at < 0 || ue_rd8(ob + at) != 6)
        continue;
    } else if (!ue_is(ob, "SwordScaleButton") && !ue_is(ob, "SwordInventoryBttnLevel"))
      continue;
    btn *b = &m.b[m.n];
    ib_menus_rect(ob, top, b->r);
    float cx = b->r[0] + b->r[2] / 2, cy = b->r[1] + b->r[3] / 2;
    if (!(b->r[2] >= 16 && b->r[2] < 900 && b->r[3] >= 16 && cx > 4 && cx < 956 && cy > 4 && cy < 540))
      continue; /* off the screen (the arena's buttons wait at its right), or not a button's size */
    int a = m.shop ? in(arrows, tag) : 0;
    if (a) { /* the shop's arrows fade in and out: never highlighted, the buttons press them (shop_step) */
      m.arrow[a - 1][0] = cx, m.arrow[a - 1][1] = cy;
      continue;
    }
    b->ob = ob, b->off = off;
    memcpy(b->tag, tag, sizeof(tag));
    m.n++;
  }
}
static btn *button(uintptr_t ob) {
  for (int i = 0; i < m.n; i++)
    if (m.b[i].ob == ob)
      return &m.b[i];
  return NULL;
}

/* -- the rows of the options and the save slots: MobileMenuList's Items and SelectedItem (its Index first) */
static uintptr_t row(void) {
  int it = ue_prop(m.list, "Items"), se = ue_prop(m.list, "SelectedItem");
  if (it < 0 || se < 0)
    return 0;
  uintptr_t d = ue_rd(m.list + it);
  int n = (int)ue_rd(m.list + it + 4), k = (int)ue_rd(m.list + se);
  if (!ue_ok(d) || n <= 0 || n > 512 || k < 0 || k >= n)
    return 0;
  uintptr_t r = ue_rd(d + 4 * k);
  return ue_ok(r) ? r : 0;
}
/* a row the list shows: the items of another kind stay in it, unseen (bIsVisible, its class's only flag) */
static int row_shows(uintptr_t items, int k) {
  uintptr_t r = ue_rd(items + 4 * k);
  int v = ue_ok(r) ? ue_prop(r, "bIsVisible") : -1;
  return v < 0 || (ue_rd(r + v) & 1);
}
static int list_slides(void) {
  int mo = m.list ? ue_prop(m.list, "Movement") : -1;
  return mo >= 0 && (ue_rd(m.list + mo) & 1);
}
/* the row above (-1) or below (1), by the game's own scrolling. A finger's drag can't be used: MobileMenuList.OnTouch
 * throws the list on by the speed of the last 4 moves however long the finger then rests, and one press went from the
 * first save slot to the last (test 54). So its Movement, what a drag leaves behind, is given just the one row's height:
 * UpdateScroll slides there (EaseOut) and stops on it, with the wheel's sound. From there while one is under way.
 * The items' list too, instead of a tap on the next one: the tap moved nothing until it was lifted, 0.1 s on; one made
 * while the list still slid stopped it short; and a press during another's tap was lost (test 57: laggy, glitchy) */
#define SLIDE 0.2f /* seconds */
static void scroll_row(int d) {
  static uintptr_t list;
  static int to;
  int it = ue_prop(m.list, "Items"), se = ue_prop(m.list, "SelectedItem"), mo = ue_prop(m.list, "Movement"),
      dr = ue_prop(m.list, "Drag");
  if (it < 0 || se < 0 || mo < 0 || dr < 0 || (ue_rd(m.list + dr) & 1)) /* a finger is on it (Drag.bIsDragging) */
    return;
  uintptr_t items = ue_rd(m.list + it), mv = m.list + mo; /* bIsMoving, OrigSelectedItem (Index, Offset), FullMovement,
                                                             TotalTime, CurrentTime */
  int n = (int)ue_rd(m.list + it + 4), at = (int)ue_rd(m.list + se), moving = ue_rd(mv) & 1;
  float off = ue_rdf(m.list + se + 4), way = 0;
  if (!ue_ok(items) || n <= 0 || n > 512 || at < 0 || at >= n)
    return;
  int from = moving && list == m.list && to >= 0 && to < n && row_shows(items, to) ? to : at, next = from + d;
  while (next >= 0 && next < n && !row_shows(items, next))
    next += d;
  if (next < 0 || next >= n)
    return; /* the first or the last */
  for (int i = at; i != next; i += next > at ? 1 : -1) { /* down: past each row left behind; up: each row come to */
    int k = next > at ? i : i - 1;
    if (k != at && !row_shows(items, k))
      continue;
    uintptr_t r = ue_rd(items + 4 * k);
    int h = ue_ok(r) ? ue_prop(r, "Height") : -1, high = h < 0 ? 0 : (int)ue_rd(r + h);
    if (high <= 0 || high > 544)
      return;
    way += next > at ? (float)high : -(float)high;
  }
  list = m.list, to = next;
  ue_wr(mv, ue_rd(mv) & ~1u);
  __sync_synchronize();
  ue_wr(mv + 4, (uint32_t)at);
  ue_wrf(mv + 8, off);
  ue_wrf(mv + 12, way + off);
  ue_wrf(mv + 16, SLIDE);
  ue_wrf(mv + 20, 0);
  __sync_synchronize();
  ue_wr(mv, ue_rd(mv) | 1);
  static int said;
  if (said++ < 60)
    ios_log("[menus] the list slides: from %d to %d of %d, %.0f pixels", at + 1, next + 1, n, (double)way);
}
/* -- the highlight, lit as Falling Fred's is, never dimmed (dimmed, it looked switched off, as the game
 * draws a touched button and one that is off at the same half brightness): the words turn the game's own orange (a
 * button's caption, a setting's name, an item's name in the results); a button with no words, or white ones on an
 * orange picture, is drawn a quarter larger (12% was too little to see, test 54). What was there is put back when it moves on, if its menu is still open and the
 * game hasn't changed it since */
#define ORANGE 0xffc850u /* R G B; an FColor in memory has blue first. The engine shows it as 255,149,20 */
#define LARGER 1.25f
static const char *const orange[] = {"CompareBttn", "RebalanceStatPoints", NULL};
static struct {
  uintptr_t ob, scene;
  int row;         /* it belongs to a row of the scene's list: it stays as long as the list */
  uintptr_t words; /* where its words' colour is, 0 for none */
  uint32_t was;
  int n; /* its place and size, made larger: 4 numbers, 6 for a skill point's button, with its picture's own size */
  uintptr_t at[6];
  float own[6], wrote[6];
} lit;
static int still_there(uintptr_t ob, uintptr_t scene) {
  uintptr_t od;
  if (!is_open(scene))
    return 0;
  int n = objects(scene, &od);
  for (int i = 0; i < n; i++)
    if (ue_rd(od + 4 * i) == ob)
      return 1;
  return lit.row;
}
static void unlight(void) {
  if (lit.ob && still_there(lit.ob, lit.scene)) {
    if (lit.words)
      ue_wr(lit.words, lit.was);
    for (int i = 0; i < lit.n; i++)
      if (ue_rdf(lit.at[i]) == lit.wrote[i])
        ue_wrf(lit.at[i], lit.own[i]);
  }
  memset(&lit, 0, sizeof(lit));
}
/* a colour property of one of ob's own texts, or of ob itself (`text` NULL) */
static uintptr_t colour(uintptr_t ob, const char *text, const char *prop) {
  int at = text ? ue_prop(ob, text) : 0;
  uintptr_t t = !text ? ob : at >= 0 ? ue_rd(ob + at) : 0;
  int c = ue_ok(t) ? ue_prop(t, prop) : -1;
  return c >= 0 ? t + c : 0;
}
/* where the colour of the button's (or the row's) own words is, 0 when it shows none now */
static uintptr_t words_of(uintptr_t ob, btn *b) {
  if (!b)
    return colour(ob, "Caption", "TextColor");
  if (ue_is(ob, "SwordBattleResultsBttnXpBar"))
    return colour(ob, "DrawItemName", "TextColor");
  if (ue_is(ob, "SwordScaleButton") && !in(orange, b->tag)) {
    int c = ue_prop(ob, "Caption");
    if (c >= 0 && (int)ue_rd(ob + c + 4) > 1) /* its letters, the last one's end included */
      return colour(ob, NULL, "CaptionColor");
  }
  return 0;
}
static void light(uintptr_t ob) {
  btn *b = ob ? button(ob) : NULL;
  /* EQUIP loses its word where it becomes the tick, and gets it back: lit the other way from then on */
  uintptr_t words = ob ? words_of(ob, b) : 0;
  int large = b && (!words || b->off); /* a word that is off is drawn dim: larger as well */
  if (lit.ob != ob || (ob && (lit.scene != m.scene || lit.words != words || (lit.n > 0) != large))) {
    unlight();
    if (!ob)
      return;
    lit.ob = ob, lit.scene = m.scene, lit.row = !b, lit.words = words;
    if (words)
      lit.was = ue_rd(words);
    if (large) {
      for (; lit.n < 4; lit.n++)
        lit.at[lit.n] = ob + O_RECT + 4 * lit.n;
      int size = ue_is(ob, "SwordInventoryBttnLevel") ? ue_prop(ob, "ImageSize") : -1;
      if (size >= 0)
        lit.at[4] = ob + size, lit.at[5] = ob + size + 4, lit.n = 6;
      for (int i = 0; i < lit.n; i++)
        lit.wrote[i] = lit.own[i] = ue_rdf(lit.at[i]);
    }
  }
  if (!ob)
    return;
  if (lit.words) {
    uint32_t c = ue_rd(lit.words), to = (lit.was & 0xff000000u) | ORANGE;
    if (c != to) {
      lit.was = c; /* the game gave it a new colour */
      ue_wr(lit.words, (c & 0xff000000u) | ORANGE);
    }
  }
  for (int i = 0; i < lit.n; i++) { /* the game moved or sized it: larger from there */
    float is = ue_rdf(lit.at[i]);
    if (is != lit.wrote[i])
      lit.own[i] = is;
  }
  for (int i = 0; i < lit.n; i++) {
    float v = i < 2 ? lit.own[i] - lit.own[i + 2] * (LARGER - 1) / 2 : lit.own[i] * LARGER;
    if (v != lit.wrote[i])
      ue_wrf(lit.at[i], lit.wrote[i] = v);
  }
}

static void set_focus(btn *b) {
  focus = b ? b->ob : 0;
  if (b)
    memcpy(focus_r, b->r, sizeof(focus_r));
}

/* the button that takes the highlight when the one that had it is gone: one now in the same place, the usual
 * choice, or the first */
static void find_focus(void) {
  if (!m.n) {
    focus = 0;
    return;
  }
  btn *b = button(focus);
  if (b && chosen) {
    memcpy(focus_r, b->r, sizeof(focus_r));
    return;
  }
  if (focus && !b && chosen) {
    float cx = focus_r[0] + focus_r[2] / 2, cy = focus_r[1] + focus_r[3] / 2;
    for (int i = 0; i < m.n; i++)
      if (fabsf(m.b[i].r[0] + m.b[i].r[2] / 2 - cx) < 8 && fabsf(m.b[i].r[1] + m.b[i].r[3] / 2 - cy) < 8 &&
          strcmp(m.b[i].tag, "GameMode_Back")) { /* ARENA MODE's red X comes where it was: SURVIVAL first */
        set_focus(&m.b[i]);
        return;
      }
  }
  /* not the player's yet: the usual choice, as soon as it shows (menus slide in) */
  btn *now = b;
  chosen = 0, b = NULL;
  int best = 0;
  for (int i = 0; i < m.n; i++) {
    int k = in(first, m.b[i].tag);
    if (k && (!best || k < best))
      best = k, b = &m.b[i];
  }
  /* a page to turn, with no usual choice on it: confirm turns it until the D-pad is used */
  if (!b && m.curl && !dpad_used) {
    focus = 0;
    return;
  }
  set_focus(b ? b : now ? now : &m.b[0]);
}

/* from the highlighted button to the next that way */
static void move(int dx, int dy) {
  float *a = focus_r;
  btn *best = NULL;
  float cost = 1e9f;
  for (int i = 0; i < m.n; i++) {
    btn *b = &m.b[i];
    if (b->ob == focus)
      continue;
    float ax = a[0] + a[2] / 2, ay = a[1] + a[3] / 2, bx = b->r[0] + b->r[2] / 2, by = b->r[1] + b->r[3] / 2;
    float gx = fmaxf(0, fmaxf(a[0], b->r[0]) - fminf(a[0] + a[2], b->r[0] + b->r[2]));
    float gy = fmaxf(0, fmaxf(a[1], b->r[1]) - fminf(a[1] + a[3], b->r[1] + b->r[3]));
    float ox = fminf(a[0] + a[2], b->r[0] + b->r[2]) - fmaxf(a[0], b->r[0]),
          oy = fminf(a[1] + a[3], b->r[1] + b->r[3]) - fmaxf(a[1], b->r[1]); /* how much they share */
    float c;
    if (dx) { /* in the row (they overlap up and down), or failing that one not far above or below it */
      float d = (bx - ax) * dx;
      if (d < 6 || gy > 200 || ox > 0.3f * fminf(a[2], b->r[2]))
        continue; /* above or below it, not beside */
      c = d + 4 * gy + 0.1f * fabsf(by - ay);
    } else {
      float d = (by - ay) * dy;
      if (d < 6 || oy > 0.3f * fminf(a[3], b->r[3]))
        continue; /* beside it, not above or below */
      c = d + 2 * gx + 0.1f * fabsf(bx - ax);
    }
    if (c < cost)
      cost = c, best = b;
  }
  if (best)
    set_focus(best), chosen = 1;
}
/* the arena's shop: the next or previous item in one of its two lists, by a tap on that list's own arrow (there only
 * while there is one that way: SwordMpEquipScene.UpdateArrowBttns) */
static void shop_step(int upgrades, int d) {
  float *a = m.arrow[2 * upgrades + (d > 0)];
  if (a[0] > 0)
    tap(a[0], a[1]);
}
/* the item screens' buttons in turn: left and right go round them, from top to bottom and left to right; the arena's
 * shop's from left to right, and from top to bottom where two are in line */
static void turn(int d) {
  int k = -1, best = -1;
  float bk = 0;
#define KEY(b) (m.shop ? (b)->r[0] * 4 + (b)->r[1] : (b)->r[1] * 4 + (b)->r[0])
  btn *f = button(focus);
  if (!f)
    return;
  k = (int)(f - m.b);
  float fk = KEY(f);
  for (int i = 0; i < m.n; i++) {
    float key = KEY(&m.b[i]);
    if (i == k || (key - fk) * d <= 0)
      continue;
    if (best < 0 || (key - bk) * d < 0)
      best = i, bk = key;
  }
  if (best >= 0)
    set_focus(&m.b[best]), chosen = 1;
}

/* -- the kinds of item, L and R held (hold, pick, let go). The game's own bar, at the bottom left,
 * is made for a finger that stays down: down on the kind it shows opens it, moved over another shows that one's items
 * at once, lifted keeps it and closes the bar (SwordInventoryItemFilterBar.OnTouch). So the port's finger stays down
 * as long as L or R is held: it opens the bar and goes to the kind before (L) or after (R); the D-pad, the left stick
 * or the other of the two moves it on, and letting go keeps the one it is on. A short press is the same, one kind on */
static struct {
  uint32_t button; /* the one held, 0 for none */
  int state;       /* 0 the bar opens, 1 its pictures take their places, 2 choosing */
  int polls;       /* in that state, or since the finger last moved */
  int let_go;
  int at, step;    /* the kind the finger is on, and how many it still moves on */
  int down;
  float x, y;
} kinds;
static int kind_spot(uintptr_t e, float *x, float *y) {
  int pos = ue_ok(e) ? ue_prop(e, "VpPos") : -1, w = ue_ok(e) ? ue_prop(e, "Width") : -1,
      h = ue_ok(e) ? ue_prop(e, "Height") : -1;
  if (pos < 0 || w < 0 || h < 0)
    return 0;
  /* MobileMenuBarItem's Width and Height are whole numbers in the engine: its place is the corner of its picture */
  float iw = (float)(int)ue_rd(e + w), ih = (float)(int)ue_rd(e + h);
  if (!(iw > 0 && iw < 300))
    iw = ue_rdf(e + w), ih = ue_rdf(e + h);
  /* it is drawn from the bar's own corner */
  float br[4];
  ib_menus_rect(m.bar, m.scene, br);
  *x = br[0] + ue_rdf(e + pos) + iw / 2, *y = br[1] + ue_rdf(e + pos + 4) + ih / 2;
  return *x >= 0 && *x < 960 && *y >= 0 && *y < 544;
}
/* each poll: `lr` what is held of L and R, `fresh` what was pressed just now, `way` a D-pad or stick press */
static void kinds_step(uint32_t lr, uint32_t fresh, uint32_t way) {
  static uint32_t wanted; /* pressed while a tap of the port's own is still on its way */
  if (!kinds.button) {
    fresh |= wanted, wanted = 0;
    if (!fresh)
      return;
    if (queued) {
      wanted = fresh;
      return;
    }
    memset(&kinds, 0, sizeof(kinds));
    kinds.button = fresh & SCE_CTRL_LTRIGGER ? SCE_CTRL_LTRIGGER : SCE_CTRL_RTRIGGER;
  }
  if (fresh) /* pressed again, or the other one, before the first has finished: that one is held now */
    kinds.button = fresh & SCE_CTRL_LTRIGGER ? SCE_CTRL_LTRIGGER : SCE_CTRL_RTRIGGER;
  kinds.let_go = !(lr & kinds.button);
  if (fresh)
    kinds.step += fresh & SCE_CTRL_LTRIGGER ? -1 : 1, chosen = 0;
  if (way)
    kinds.step += way == SCE_CTRL_UP || way == SCE_CTRL_LEFT ? -1 : 1;
  int it = ue_prop(m.bar, "Items"), cur = ue_prop(m.bar, "CurSelectedItem"),
      ctl = ue_prop(m.bar, "SelectedControlIndex"), max = ue_prop(m.bar, "bIsMaximized");
  uintptr_t d = it >= 0 ? ue_rd(m.bar + it) : 0;
  int n = it >= 0 ? (int)ue_rd(m.bar + it + 4) : 0, k = ctl >= 0 ? (int)ue_rd(m.bar + ctl) : -1,
      c = cur >= 0 ? (int)ue_rd(m.bar + cur) : -1;
  if (max < 0 || !ue_ok(d) || n < 3 || n > 32 || k < 0 || k >= n) {
    kinds.button = 0, kinds.down = 0;
    return;
  }
  static int placed;
  kinds.polls++;
  if (kinds.state == 0) {
    if ((ue_rd(m.bar + max) >> 1) & 1) /* open: the second of the class's two flags */
      kinds.state = 1, kinds.polls = 0;
    else if (kinds.polls > 90 || (!kinds.down && !kind_spot(ue_rd(d + 4 * k), &kinds.x, &kinds.y)))
      kinds.button = 0, kinds.down = 0;
    else
      kinds.down = 1; /* on the kind the bar shows */
    return;
  }
  if (kinds.state == 1) {
    if (kinds.polls < 8 || list_slides()) /* the slide ends on the item it was for, of the kind before */
      return;
    kinds.state = 2, kinds.at = c < 0 || c >= n ? 0 : c;
    placed = 0; /* even with nothing to move on, it goes to the kind chosen: lifted off the one the bar shows, the bar
                   would stay open */
  }
  if (kinds.step || !placed) {
    placed = 1;
    for (int by = kinds.step < 0 ? -1 : 1; kinds.step; kinds.step -= by)
      do
        kinds.at = (kinds.at + by + n) % n;
      while (kinds.at == k);
    if (kind_spot(ue_rd(d + 4 * kinds.at), &kinds.x, &kinds.y)) {
      kinds.down = 1, kinds.polls = 0;
      static int said;
      if (said++ < 200)
        ios_log("[menus] kinds of item: %d of %d at %.0f,%.0f", kinds.at, n, (double)kinds.x, (double)kinds.y);
    }
    return;
  }
  if (kinds.let_go && kinds.polls >= 3) /* the game has seen it there */
    kinds.button = 0, kinds.down = 0;
}

static int held_finger(float *x, float *y) {
  *x = kinds.x, *y = kinds.y;
  return kinds.down;
}

/* -- a D-pad press (or one held: again after 0.4 s, then every 0.15 s; lists need 0.25 s to move) */
static void press(uint32_t b) {
  int dx = b == SCE_CTRL_LEFT ? -1 : b == SCE_CTRL_RIGHT, dy = b == SCE_CTRL_UP ? -1 : b == SCE_CTRL_DOWN;
  dpad_used = 1;
  if (m.kind == OPTIONS) {
    if (!strcmp(m.cls, "SwordSaveGameScene")) {
      if (dy) /* its arrows are covered here (TouchProtect) */
        scroll_row(dy);
      else if (!focus)
        find_focus();
      else
        move(dx, 0);
      return;
    }
    if (dy) { /* the list's own arrows: what shows of them above and below the rows */
      tap(480, dy < 0 ? 17 : 522);
      return;
    }
    uintptr_t r = row();
    if (r && ue_is(r, "SwordOptionListSlider")) { /* the ends of its track: a step that way */
      float lr[4];
      ib_menus_rect(m.list, m.scene, lr);
      tap(lr[0] + (dx < 0 ? 482 : 769), lr[1] + 46);
      return;
    }
    if (r && ue_is(r, "SwordOptionListBox")) { /* its two arrows */
      float lr[4];
      ib_menus_rect(m.list, m.scene, lr);
      tap(lr[0] + (dx < 0 ? 478 : 772), lr[1] + 32);
      return;
    }
  } else if (m.shop) {
    if (dy) { /* what is worn; L and R go through its upgrades */
      shop_step(0, dy);
      chosen = 0; /* another item: the highlight is on its UPGRADE again */
      return;
    }
    if (!button(focus))
      find_focus();
    turn(dx);
    return;
  } else if (m.kind == ITEMS) {
    if (dy) { /* the item above or below the chosen one */
      scroll_row(dy);
      chosen = 0; /* another item: the highlight is on its EQUIP or BUY again. Left on the corner's button, the next
                     press went from the inventory to the store (test 56) */
      return;
    }
    if (!focus)
      find_focus();
    turn(dx);
    return;
  }
  if (!focus) { /* the highlight shows first */
    find_focus();
    return;
  }
  move(dx, dy);
}

/* the way the D-pad, or the left stick pushed most of the way, points now (one SCE_CTRL_ direction, or 0) */
static uint32_t pad_way(void) {
  static const uint32_t ways[] = {SCE_CTRL_UP, SCE_CTRL_DOWN, SCE_CTRL_LEFT, SCE_CTRL_RIGHT};
  static uint32_t stick;
  SceCtrlData pad;
  if (sceCtrlPeekBufferPositive(0, &pad, 1) < 1)
    return 0;
  for (int i = 0; i < 4; i++)
    if (pad.buttons & ways[i])
      return ways[i];
  /* the left stick: past 80 of 128 it points a way, and does until it is back under 50 */
  int x = (int)pad.lx - 128, y = (int)pad.ly - 128, m2 = x * x + y * y;
  if (m2 < 50 * 50)
    stick = 0;
  else if (m2 > 80 * 80)
    stick = abs(x) > abs(y) ? (x < 0 ? SCE_CTRL_LEFT : SCE_CTRL_RIGHT) : (y < 0 ? SCE_CTRL_UP : SCE_CTRL_DOWN);
  return stick;
}
int ib_menus_is(const char *cls) { return m.scene && !strcmp(m.cls, cls); }
int ib_menus_heal(float *x, float *y) {
  uintptr_t od;
  int on = m.scene ? objects(m.scene, &od) : 0;
  for (int i = 0; i < on; i++) {
    uintptr_t ob = ue_rd(od + 4 * i);
    if (!ue_ok(ob) || !ue_is(ob, "SwordHealthPotionBttn") || (ue_rd(ob + O_FLAGS) & HIDDEN))
      continue;
    /* the button does nothing with no potion left, or in full health (SwordHealthPotionBttn.OnTouch) */
    int pl = ue_prop(ob, "SwordPlayer");
    uintptr_t p = pl >= 0 ? ue_rd(ob + pl) : 0;
    int left = ue_ok(p) ? ue_prop(p, "CurrentHealthPotions") : -1, hp = ue_ok(p) ? ue_prop(p, "Health") : -1,
        top = ue_ok(p) ? ue_prop(p, "HealthMax") : -1;
    if (left >= 0 && hp >= 0 && top >= 0 &&
        ((int)ue_rd(p + left) <= 0 || (int)ue_rd(p + hp) >= (int)ue_rd(p + top)))
      return 0;
    float r[4];
    ib_menus_rect(ob, m.scene, r);
    *x = r[0] + r[2] / 2, *y = r[1] + r[3] / 2;
    return *x > 0 && *x < 960 && *y > 0 && *y < 544;
  }
  return 0;
}

static int confirm_scene_ok = 1; /* 0: confirm was held when the menu changed: it waits to be let go */
/* "Start Bloodline" on the game's title: START alone starts it, so the START button is drawn where the word
 * was, as Sony's games show it (tutorial_texts.h leaves the word out in every language). The caption moves right to
 * make room, the two together in the middle as it was, and the button fades in and out with it */
#include "start_layout.h"
int ib_menus_start(float *x, float *y, float *alpha) {
  static float wrote, left; /* the caption's button, moved; and where its words last began */
  uintptr_t od;
  int on = ib_menus_bloodline() ? objects(m.scene, &od) : 0;
  for (int i = 0; i < on; i++) {
    uintptr_t ob = ue_rd(od + 4 * i);
    char tag[32];
    if (!ue_ok(ob))
      continue;
    ue_str(ob + O_TAG, tag, sizeof(tag));
    if (strcmp(tag, "StartGameBttn"))
      continue;
    if (ue_rd(ob + O_FLAGS) & HIDDEN)
      return 0;
    if (ue_rdf(ob + O_RECT) != wrote)
      ue_wrf(ob + O_RECT, wrote = ue_rdf(ob + O_RECT) + START_MOVE), left = 0;
    float r[4];
    ib_menus_rect(ob, m.scene, r);
    int ca = ue_prop(ob, "DrawCaption"), po = -1, si = -1, op = ue_prop(m.scene, "Opacity");
    uintptr_t t = ca >= 0 ? ue_rd(ob + ca) : 0;
    if (ue_ok(t))
      po = ue_prop(t, "DrawPos"), si = ue_prop(t, "DrawSize");
    if (po < 0 || si < 0 || op < 0)
      return 0;
    /* a caption in two sizes is drawn a part at a time, each put here for a moment: only the whole one counts */
    float at = ue_rdf(t + po), w = ue_rdf(t + si);
    if (w > 10 && w < 900 && fabsf(at + w / 2 - (r[0] + r[2] / 2)) < 1)
      left = at;
    if (!(left > 0))
      return 0;
    *x = left - START_GAP - START_WIDTH / 2.0f, *y = r[1] + r[3] / 2 + START_DOWN;
    *alpha = ue_rdf(ob + O_OPACITY) * ue_rdf(m.scene + op);
    return *x > 0 && *x < 960 && *y > 0 && *y < 544;
  }
  return 0;
}

int ib_menus_bloodline(void) { return m.scene && !strcmp(m.cls, "SwordTitleMenuScene"); }

/* a tutorial's words over the game or over a menu, with no button of its own: every finger goes on to what is under it
 * (SwordTutorialPopup.OnSceneTouch), so the sticks and buttons do too */
int ib_menus_words(uintptr_t scene) {
  uintptr_t od;
  if (!ue_ok(scene) || !ue_is(scene, "SwordTutorialPopup"))
    return 0;
  int n = objects(scene, &od);
  for (int i = 0; i < n; i++) {
    uintptr_t ob = ue_rd(od + 4 * i);
    if (ue_ok(ob) && (ue_rd(ob + O_FLAGS) & (ACTIVE | HIDDEN)) == ACTIVE)
      return 0;
  }
  return 1;
}

int ib_menus_confirm(float *x, float *y) {
  if (!confirm_scene_ok || kinds.button) /* or L or R holds the bar open: one finger at a time */
    return -1;
  if (m.kind == OPTIONS && strcmp(m.cls, "SwordSaveGameScene")) {
    uintptr_t r = row();
    if (!r || (!ue_is(r, "SwordOptionListButton") && !ue_is(r, "SwordOptionListCheckBox")))
      return -1;
    float lr[4];
    ib_menus_rect(m.list, m.scene, lr);
    *x = lr[0] + 740, *y = lr[1] + 47; /* the row's button or tick (Left 700, Top 15 of 640, 80 wide) */
    return 1;
  }
  btn *b = button(focus);
  if (!b)
    return 0;
  chosen = 1; /* pressed: it stays there, for a second skill point or the next upgrade */
  if (b->off)
    return -1;
  *x = b->r[0] + b->r[2] / 2, *y = b->r[1] + b->r[3] / 2;
  return 1;
}

static void say(void) {
  static struct {
    char cls[40];
    int n;
  } said[32]; /* the first 4 times each menu opens, so the ones found late are in the log too */
  int k = 0;
  while (k < 32 && said[k].n && strcmp(said[k].cls, m.cls))
    k++;
  if (k == 32 || said[k].n >= 4)
    return;
  memcpy(said[k].cls, m.cls, sizeof(m.cls));
  said[k].n++;
  ios_log("[menus] %s: %d buttons%s%s%s", m.cls, m.n,
          m.kind == OPTIONS ? ", a list of rows" : m.kind == ITEMS ? ", a list of items" : "",
          m.curl ? ", a page curl" : "", m.results ? ", a fight's results" : m.shop ? ", the arena's shop" : "");
  for (int i = 0; i < m.n && i < 16; i++)
    ios_log("[menus]   %s at %.0f,%.0f %.0fx%.0f%s", m.b[i].tag, (double)m.b[i].r[0], (double)m.b[i].r[1],
            (double)m.b[i].r[2], (double)m.b[i].r[3], m.b[i].ob == focus ? " (highlighted)" : "");
  if (m.list) {
    char c[40];
    uintptr_t r = row();
    ue_class(r, c, sizeof(c));
    float lr[4];
    ib_menus_rect(m.list, m.scene, lr);
    ios_log("[menus]   its list at %.0f,%.0f %.0fx%.0f, on a %s", (double)lr[0], (double)lr[1], (double)lr[2],
            (double)lr[3], c);
  }
}

void ib_menus_poll(uintptr_t top, uintptr_t st, int n, uintptr_t curl, int startup) {
  n_stack = 0;
  for (int i = 0; i < n && i < 16; i++)
    stack[n_stack++] = ue_rd(st + 4 * i);
  uintptr_t was = m.scene;
  read_menu(startup ? 0 : top, curl);
  SceCtrlData pad;
  if (sceCtrlPeekBufferPositive(0, &pad, 1) < 1)
    memset(&pad, 0, sizeof(pad));
  uint32_t confirm = SCE_CTRL_CROSS | SCE_CTRL_CIRCLE;
  if (by_touch && (pad.buttons || pad_way()))
    by_touch = 0;
  if (m.scene != was) {
    if (was) { /* kept for when it is on top again */
      memmove(seen + 1, seen, sizeof(seen) - sizeof(seen[0]));
      seen[0].scene = was, seen[0].focus = focus;
    }
    focus = 0, chosen = 0, dpad_used = 0, queued = 0, tap_step = 0, kinds.button = 0, kinds.down = 0;
    for (int i = 0; i < 8 && m.scene; i++)
      if (seen[i].scene == m.scene && button(seen[i].focus)) {
        set_focus(button(seen[i].focus));
        chosen = 1;
        break;
      }
    if (pad.buttons & confirm)
      confirm_scene_ok = 0; /* it did its work on the last one */
  }
  if (!(pad.buttons & confirm))
    confirm_scene_ok = 1;
  if (!m.scene) {
    unlight();
    return;
  }
  find_focus();
  if (m.scene != was)
    say();

  static uint32_t held;
  static uint64_t again;
  uint64_t t = sceKernelGetProcessTimeWide();
  uint32_t now = pad_way();
  if (now != held)
    held = now, again = now ? t + 400000 : 0;
  else if (!now || t < again)
    now = 0;
  else
    again = t + (m.kind == BUTTONS && !m.shop ? 150000 : 250000);
  static uint32_t lr_held;
  uint32_t lr = pad.buttons & (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER), fresh = lr & ~lr_held;
  lr_held = lr;
  if (m.kind == ITEMS && m.bar)
    kinds_step(lr, fresh, now);
  else
    kinds.button = 0, kinds.down = 0;
  static uint32_t late; /* pressed while a tap of the port's own was still on its way: it comes after it, not lost */
  if (m.scene != was || kinds.button)
    late = 0;
  if (queued)
    late = now ? now : late, now = 0;
  else
    now = now ? now : late, late = 0;
  if (now && (m.n || m.list) && !kinds.button)
    press(now);
  if (m.shop && fresh && !queued)
    shop_step(1, fresh & SCE_CTRL_LTRIGGER ? -1 : 1);

  light(by_touch ? 0 : m.kind == OPTIONS && strcmp(m.cls, "SwordSaveGameScene") ? row() : focus);
}

/* a finger puts the highlight out, and it comes back on what was touched last */
int ib_menus_finger(float x, float y, int down) {
  by_touch |= down;
  for (int i = 0; m.scene && down && i < m.n; i++) {
    float *r = m.b[i].r;
    if (x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3])
      set_focus(&m.b[i]), chosen = 1;
  }
  return 0; /* the tap stays the game's */
}
