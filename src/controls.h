/* controls.h -- Infinity Blade's Vita buttons on the game's own touch zones, where they are now */
#ifndef IB_CONTROLS_H
#define IB_CONTROLS_H

#include <stdint.h>

void ib_controls_install(void);                          /* ios_port.after_load */
void ib_controls_poll(void);                             /* ios_port.poll */
int ib_button_spot(uint32_t button, float *x, float *y); /* ios_port.button_spot */
int ib_pause_spot(float *x, float *y);                   /* ios_port.pause_spot */
int ib_look_spot(float *x, float *y);                     /* ios_port.look_spot */
int ib_sticks_rest(void);                                 /* ios_port.sticks_rest */
int ib_draw_area(float *x, float *y, float *w, float *h); /* ios_port.draw_area */
int ib_paused(void);                                      /* ios_port.paused */
void ib_achievements_install(uintptr_t slide);             /* achievements.c */
void ib_render_thread_install(uintptr_t slide);            /* render_thread.c */
void ib_render_thread_poll(void);
int ib_patch2(uintptr_t at, uint16_t old, uint16_t new_); /* two bytes of the game's code: 1 when they were `old` */
void ib_startup_install(uintptr_t slide);                 /* startup.c */
void ib_startup_poll(int start);
int ib_busy(void);                                        /* ios_port.busy */

#endif
