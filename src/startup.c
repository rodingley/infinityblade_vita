/* startup.c -- Infinity Blade starts by itself as soon as it has loaded, with no start button to press.
 *
 * With its first frame the game's script says `mobile ShowStartButton MobileGameStartMatch`, and waits for that command
 * to be run. The game's app (IPhoneAppDelegate's ShowStartButtonWithExecCommand:, 0x75cd80) keeps the command. With no
 * video it runs it at once; with one it puts its start button (Start.png) over it, and the button's press
 * (OnStartButtonPressed) runs it, stops the video and takes the start-up views away. Nothing else waits for the button.
 * So the button is never made, and the port sends that press.
 *
 * The video (Default.m4v, 66 s) is the three logos and the game's title being drawn, over at 14.6 s; the rest is the title
 * alone, there for the button. So then its sound fades out and it goes, and the game's own loading screen (MapLoad: black, with its
 * turning circle) takes its place until the game has loaded, as in Infinity Blade II. With no video left the game then
 * starts by itself. If it has loaded before the logos are over it starts right after them, or when START is pressed. */
#include <stdint.h>
#include <string.h>

#include <psp2/appmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2common/defs.h>

#include "controls.h"
#include "iosloader.h"

/* where the game makes its button (movw r0), after its checks for no video: on to the end of the method (b 0x75cf88) */
#define MAKE_BUTTON 0x75ce0eu
#define MOVW 0xf644 /* and its number: the movt after it is another by now, the loader has moved its address */
#define MOVW_IMM 0x5094
#define B_END 0xe0bb
#define LOGOS_US 14500000 /* the logos and the title being drawn, from when the video is asked for: 0.4 s before its first picture */
#define FADE_US 600000    /* then its sound fades out, before it goes */

/* the loader's Objective-C (its objc.h), for the game's app and the video */
typedef void *id;
void *ios_sel(const char *name);
id ios_class(const char *name);
extern void *ios_msgsend;
id ios_str(const char *text);
#define SEND(type, to, what) ((type(*)(id, void *))ios_msgsend)(to, ios_sel(what))

void ib_startup_install(uintptr_t slide) {
  uintptr_t at = MAKE_BUTTON + slide;
  if (*(volatile uint16_t *)(at + 2) == MOVW_IMM && ib_patch2(at, MOVW, B_END))
    ios_log("[start] the game makes no start button: it starts by itself once it has loaded");
  else
    ios_log("[start] not the code the port knows: the start button shows until then");
}

/* a system screen (the Quick Menu) is over the game */
static int covered(void) {
  SceAppMgrAppState s = {0};
  return _sceAppMgrGetAppState(&s, sizeof(s), PSP2_SDK_VERSION) >= 0 && s.isSystemUiOverlaid;
}

/* The video's sound as it goes into the loader's mixer: this port links the loader's ios_movie_mix() under __real_ and
 * this one in its place (CMakeLists.txt), so the fade is this game's alone */
static volatile int fading;
void __real_ios_movie_mix(int32_t *acc, int frames, int rate);
void __wrap_ios_movie_mix(int32_t *acc, int frames, int rate) {
  static int32_t own[2 * 1024];
  static int left; /* what is left of the fade, in samples */
  int all = (int)((int64_t)FADE_US * rate / 1000000);
  if (!fading)
    left = all;
  if (!fading || frames > 1024) {
    __real_ios_movie_mix(acc, frames, rate);
    return;
  }
  memset(own, 0, sizeof(own));
  __real_ios_movie_mix(own, frames, rate);
  for (int i = 0; i < frames; i++) {
    acc[2 * i] += (int32_t)((int64_t)own[2 * i] * left / all);
    acc[2 * i + 1] += (int32_t)((int64_t)own[2 * i + 1] * left / all);
    left -= left > 0;
  }
}

/* at each touch poll (main thread; never while a pop-up is up, so the game waits for the update message to be
 * answered). start: START has just been pressed */
void ib_startup_poll(int start) {
  static id run;                 /* the last command that was run: the app keeps it, so a new one is another object */
  static uint64_t began, leaves; /* when the video began to play, and to fade out; 0: it doesn't */
  id app = SEND(id, ios_class("IPhoneAppDelegate"), "GetDelegate");
  if (!app)
    return;
  uint64_t t = sceKernelGetProcessTimeWide();
  id video = SEND(id, app, "MoviePlayer"), command = SEND(id, app, "StartButtonExecCommand");
  if (video && SEND(int, video, "playbackState") == 1) {
    if (!began)
      began = t, leaves = 0, fading = 0;
    if (!leaves && ((start && command != run) || t - began >= LOGOS_US)) {
      leaves = t, fading = 1;
      ios_log("[start] %s: the intro video fades out", start && command != run ? "START pressed" : "the logos are over");
    }
    if (!leaves || t - leaves < FADE_US)
      return;
    if (command == run) {
      ios_log("[start] the game's loading screen until it has loaded");
      began = 0;
      SEND(void, app, "HideSplashScreen");
      ((void (*)(id, void *, id))ios_msgsend)(app, ios_sel("ShowSplashScreen:"), ios_str("MapLoad"));
      return;
    }
  } else if (began) {
    began = 0;
    ios_log("[start] the intro video has ended");
  }
  if (!video && command != run) { /* no video: the game ran it by itself */
    run = command;
    ios_log("[start] the game has loaded and started by itself");
  }
  if (command == run || covered())
    return;
  ios_log("[start] the game has loaded and is started");
  run = command, began = 0;
  SEND(void, app, "OnStartButtonPressed");
}
