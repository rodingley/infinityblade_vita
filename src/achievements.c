/* achievements.c -- Infinity Blade's Game Center achievements as PS Vita trophies (trophy n is achievement n).
 *
 * The game's script gives every achievement in one place, SwordGame.SwordBasePC.UnlockAchievement(byte
 * AchievementId, optional bool bSilent): once its achievements count as read (the loader's GKAchievementDescription
 * answers that at start-up), it asks the online layer for the list, UOnlineSubsystemGameCenter::execGetAchievements
 * (0x77b40c), to see whether this one is new. The port notes the id there, from the script function's own values,
 * and lets the game's function run as before. Its list is empty without Game Center, so the game's own banner
 * doesn't show: the Vita's trophy notice does. The script gives past progress again each time a save is loaded
 * (SwordPlayer.CheckForMissingAchievements), so nothing earned before is missed. */
#include <stdint.h>

#include "controls.h"
#include "iosloader.h"
#include "ue3.h"

#define FN_GET 0x77b40d /* execGetAchievements */
static const uint32_t slots[] = {0x9634a4, 0x9635a8}; /* the two native function tables that hold it */
/* FFrame, the script's running function (execGetAchievements, 0x77b43a, and a local's read, 0x809c4) */
#define F_LOCALS 0x1c

__attribute__((used)) uintptr_t ib_orig_get;

/* the script function's first two values: AchievementId (a byte) at 0, bSilent (a word, 0 or 1) at 4 */
__attribute__((used)) void ib_achievement(uintptr_t frame) {
  static int lines;
  uintptr_t v = frame ? *(uintptr_t *)(frame + F_LOCALS) : 0; /* on the game's own thread and its stack: both are there */
  if (!v)
    return;
  uint32_t id = *(uint8_t *)v, silent = *(uint32_t *)(v + 4);
  if (lines < 100) {
    lines++;
    ios_log("[trophy] the game gives achievement %u%s", (unsigned)id, silent & 1 ? " (from the save)" : "");
  }
  if (id >= 1 && id <= 60 && silent <= 1)
    ios_trophy((int)id);
}

/* as the touch hooks (controls.c), but it runs C: on an 8-byte aligned stack (the game's is 4), with everything the
 * game's function is called with put back */
__attribute__((naked)) static void hook_get(void) {
  __asm__ volatile("push {r0-r4, lr}\n"
                   "mov r4, sp\n"
                   "bic r3, r4, #7\n"
                   "mov sp, r3\n"
                   "mov r0, r1\n"
                   "bl ib_achievement\n"
                   "mov sp, r4\n"
                   "pop {r0-r4, lr}\n"
                   "movw ip, #:lower16:ib_orig_get\n"
                   "movt ip, #:upper16:ib_orig_get\n"
                   "ldr ip, [ip]\n"
                   "bx ip\n");
}

void ib_achievements_install(uintptr_t slide) {
  int n = 0;
  for (int i = 0; i < 2; i++) {
    volatile uint32_t *p = (volatile uint32_t *)(slots[i] + slide);
    if (*p != FN_GET + slide) {
      ios_log("[trophy] %08x holds %08x, not the game's %08x: left alone", (unsigned)(slots[i] + slide), (unsigned)*p,
              (unsigned)(FN_GET + slide));
      continue;
    }
    ib_orig_get = FN_GET + slide;
    *p = (uint32_t)(uintptr_t)hook_get;
    n++;
  }
  ios_log("[trophy] %d of 2 hooks on the game's achievements", n);
}
