/* menus.h -- the D-pad and confirm button in Infinity Blade's menus, and the port's "Found a bug?" button */
#ifndef IB_MENUS_H
#define IB_MENUS_H

#include <stdint.h>

/* each touch poll: the menu scene on top (0 for none), the array of all the open ones, and the page curl */
void ib_menus_poll(uintptr_t top, uintptr_t stack, int n, uintptr_t curl, int startup);
/* 1 on the page "Start Bloodline 2": the game takes a finger anywhere on it as the start */
int ib_menus_bloodline(void);
/* where confirm presses: 1 with the highlighted button's middle; 0 when the menu has none; -1 for nothing at all */
int ib_menus_confirm(float *x, float *y);
int ib_menus_picked(void);                            /* the player has moved the highlight to one of its buttons */
int ib_menus_frame(float r[4], float *alpha);         /* ios_port.frame_at: what is lit with no words of its own */
void ib_menus_tap_at(float x, float y);               /* a tap of the port's own there, next */
int ib_menus_start(float *x, float *y, float *alpha); /* ios_port.sign_at */
int ib_menus_tap(float *x, float *y);              /* ios_port.tap */
int ib_menus_finger(float x, float y, int down);   /* ios_port.finger */
void ib_menus_rect(uintptr_t obj, uintptr_t scene, float r[4]); /* a menu object's place on the screen */

/* 1 with the health potion's button when the menu on top shows it */
int ib_menus_heal(float *x, float *y);
/* the menu on top is this class of the game's */
int ib_menus_is(const char *cls);
/* this menu only shows a tutorial's words: what is under it takes every finger */
int ib_menus_words(uintptr_t scene);

#endif
