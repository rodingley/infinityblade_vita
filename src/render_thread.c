/* render_thread.c -- Infinity Blade draws on a thread of its own, beside its game thread, on another of the Vita's CPUs.
 *
 * Unreal Engine 3 has a rendering thread, and this build has it whole, but it never starts: the engine starts it when it
 * counts 2 or more CPU threads (PreInit, 0x77ed40), and its iPhone start-up (0x74c39c) always writes 1. So the game's
 * thread ran the fights' logic and every OpenGL call, 20 to 26 ms a frame, more than the 16.7 of a 60 Hz screen. With 3
 * written there the engine starts it by itself, as another Unreal Engine 3 port for the Vita does (Dark Meadow).
 * Everything here was read from the 1.4.3 executable (armv7); a different one is left alone. */
#include <stdint.h>

#include "controls.h"
#include "iosloader.h"

#define COUNT 0x74c3a0u   /* movs r1, #1: the number of CPU threads */
/* the queue of commands between the two threads: the game's puts one in (two ends of it), the drawing thread takes one */
static const uint32_t barriers[] = {0x544a4, 0x544c0, 0x544da};
#define IS_ON 0x9f966cu   /* 1 while the engine draws on a thread of its own */
#define LAG 0x9fb004u        /* GSystemSettings' OneFrameThreadLag: 1, the game's thread may be a frame ahead */

static uintptr_t is_on, lag;

/* two bytes of the game's code; the words around them hold addresses the loader has moved, so they are read first */
int ib_patch2(uintptr_t at, uint16_t old, uint16_t new_) {
  uintptr_t w = at & ~3u;
  int up = (at & 2) ? 16 : 0;
  uint32_t was = *(volatile uint32_t *)w, now = (was & ~(0xffffu << up)) | (uint32_t)new_ << up;
  return (was >> up & 0xffff) == old && ios_patch(w, &was, &now, 1);
}

void ib_render_thread_install(uintptr_t slide) {
  uintptr_t count = COUNT + slide;
  int known = *(volatile uint16_t *)count == 0x2101;
  for (int i = 0; i < 3; i++) {
    volatile uint16_t *b = (volatile uint16_t *)(barriers[i] + slide);
    known = known && b[0] == 0xf3bf && b[1] == 0x8f4e;
  }
  if (!known) {
    ios_log("[render] not the code the port knows: the game's own thread draws, as on the iPhone");
    return;
  }
  /* the queue's barriers order writes only (dsb st), but the drawing thread reads how far the queue goes, then what is in
   * it: full ones (dsb sy), or it could read a command before it is there */
  int done = 1;
  for (int i = 0; i < 3; i++)
    done = done && ib_patch2(barriers[i] + slide + 2, 0x8f4e, 0x8f4f);
  if (!done || !ib_patch2(count, 0x2101, 0x2103)) {
    ios_log("[render] the game's code couldn't be changed: its own thread draws, as on the iPhone");
    return;
  }
  /* the two threads wait for each other in loops of sched_yield(): it sleeps for a moment there, or a thread with nothing
   * to do keeps a CPU busy. The drawing thread builds the shaders now, on the stack the game's thread had for it */
  ios_threads_setup(100, 2 * 1024 * 1024);
  is_on = IS_ON + slide, lag = LAG + slide;
  ios_log("[render] the game is told of 3 CPU threads: it will draw on a thread of its own");
}

/* on the main thread, at each touch poll: says once that it started */
void ib_render_thread_poll(void) {
  static int said;
  if (!said && is_on && *(volatile uint32_t *)is_on) {
    said = 1;
    ios_log("[render] the drawing thread is on; the game's may be a frame ahead of it (OneFrameThreadLag): %u",
            (unsigned)*(volatile uint32_t *)lag);
  }
}
