/* Infinity Blade (1.4.3) for the PS Vita: the game's own parts. The iOS
 * loader (iOSLoader) does the rest. */
#include <stddef.h>

#include <psp2/apputil.h>
#include <psp2/ctrl.h>
#include <psp2/system_param.h>

#include "config.h"
#include "controls.h"
#include "credit_layout.h"
#include <string.h>

#include "iosloader.h"
#include "menus.h"
#include "tutorial_buttons.h"
#include "tutorial_texts.h"
#include "updater.h"

/* analytics, and IPhoneHome (Epic's game statistics sent home): left out of the port (its rules) */
static const char *const quiet[] = {"Flurry", "Apsalar", "IPhoneHome", NULL};

/* the Vita's buttons as Sony would lay them out for Infinity Blade, each a finger on
 * one of the game's own touch zones, so the game behaves exactly as for a finger. Where each presses is read live
 * from the game's zones (controls.c: only zones the game uses now, at their spot and size now); the spots below
 * (IPhone-SwordGame.ini's MobileInputZones, at their middles, in pixels of the 960x544 screen) are kept for when
 * the zones can't be read. The left stick slashes, the right stick looks
 * around (and draws spells); the D-pad is kept for the menus (on the dodge spots outside a fight it pressed the
 * health potion) */
static const ios_button buttons[] = {
  {SCE_CTRL_LTRIGGER, 53, 511},  /* SwordDodgeLeft: X 0, Y -0.12, 0.11 x 0.12 of the screen (bottom left) */
  {SCE_CTRL_RTRIGGER, 912, 518}, /* SwordDodgeRight: X -0.11, Y -0.12, 0.11 x 0.12 (bottom right); the spot is also
                                    inside SkipMatineeZone (X -0.085, Y -0.081, 0.071 x 0.066), so in a cutscene R
                                    fast-forwards it */
  {SCE_CTRL_CROSS, 480, 272},    /* the middle of the screen: held, CenterSwipeHoldZone blocks (the whole screen);
                                    tapped, a sword clash's mash (SwordClashMashTap, the whole screen), "tap to
                                    continue", or what the camera is aimed at when exploring */
  {SCE_CTRL_SQUARE, 50, 71},     /* SwordSuperMoveRender: the super move's gauge, X 0.0048, Y 0.06, 0.094 x 0.141 (top
                                    left, so the left face button) */
  {SCE_CTRL_TRIANGLE, 915, 71},  /* SwordCastMagicRender: the magic gauge, X -0.094, Y 0.06, 0.094 x 0.141 (top right) */
  {SCE_CTRL_START, 480, 20},     /* PauseGameZone: X 0.432, Y 0, 0.137 x 0.075 (top middle) */
  {SCE_CTRL_CIRCLE, 908, 499},   /* menus only: the page curl at the bottom right (back, or on to the next page) */
};

/* the frame rate: the game smooths its frame rate up to 35 (Engine.Engine's MaxSmoothedFrameRate), which doesn't
 * divide the Vita's 60 Hz screen, so its frames came unevenly; a steady 30 (every second refresh) held with no late
 * frames. 60 (every refresh) held at 59.9, the game's own work 8-16 ms a frame, and slow frames only at loading screens, and felt a lot smoother: kept. Same length as the game's own values (port rule: its file keeps its size) */
static const ios_setting settings[] = {
  {"Engine.Engine", "MaxSmoothedFrameRate", "60"},
  {"Engine.Client", "MinDesiredFrameRate", "60.000000"},
  /* port rule: what sells or goes online is left out. Each "true" becomes "0" padded to the same length: the
   * engine reads a true/false setting as its first word, and "0" is false. Kept: the IB2 icon (to become "Found a
   * bug?") and Arena mode (its Survival is played offline) */
  {"SwordGame.SwordPauseMenuScene", "bShowBookUpsell", "0   "}, /* the Awakening book's icon */
  {"SwordGame.SwordPauseMenuScene", "bShowIB3Upsell", "0   "},  /* the Infinity Blade III icon */
  {"SwordGame.SwordUserOptionsList", "bShowIB2", "0   "},       /* the options' store links */
  {"SwordGame.SwordUserOptionsList", "bShowIB3", "0   "},
  {"SwordGame.SwordUserOptionsList", "bShowIBA", "0   "},
  {"SwordGame.SwordUserOptionsList", "bShowIBR", "0   "},
  {"SwordGame.SwordUserOptionsList", "bShowOnlineHelp", "0   "}, /* a web page */
  {"SwordGame.SwordUserOptionsList", "bShowRate", "0   "},       /* rating it on the App Store */
  {"SwordGame.SwordBasePC", "bCanBuyGoldFromStore", "0   "},     /* buying gold with money */
};

/* the "NEW! CONTENT PACK" panels (update news, with store links and gold for money) are never shown: the game's
 * script (SwordGame.SwordPC.DoShowContentPackInfo, in SwordGame.xxx) compares the last one it showed, kept as the
 * player-profile number "IPhoneHome::LastTutorialContent" in NSUserDefaults, with its CurrentContentPack (4 in
 * 1.4.3) and shows the next one when it is lower. Given 4 before the first start, it has none left to show */
static const ios_default first_defaults[] = {
  {"IPhoneHome::LastTutorialContent", "4"},
};

/* the game's scripts and menus, changed as they are read (never on the card), each only where the game's own bytes
 * are found */
#define SG "CookedIPhone/SwordGame.xxx"
/* SwordPauseMenuScene.OnTouchMenuObject, what a tap on the three advert icons does (0x1d2496, 230 bytes): in place of
 * the adverts' pop-ups, the Infinity Blade II icon's opens the game's own message with an OK button,
 * SwordPC.GenericPopupMessage(title, message), as the script itself calls it a few lines on for Arena mode. The other
 * two icons are never shown, and their part is filled with statements never reached: the script keeps its length on
 * the card (230) and in memory (302, where each of its 18 references takes 8 bytes, not 4) */
static const char bug_popup[] =
    "\x07\x56\x02\x7a\x19\x00\x78\x1e\x00\x00\x09\x00\x8f\xfc\xff\xff\x00\x01\x8f\xfc\xff\xff\x1f"
    "IB2Upsell"
    "\x00\x16\x19\x01\xf6\x08\x00\x00\x71\x00\x00\x00\x00\x00\x00\x1b\x99\x0d\x00\x00\x00\x00\x00\x00"
    "\x1f"
    "Found a bug? Tell rodi"
    "\x00\x1f"
    "Discord: rodingley\n"
    "Instagram: @rodingley\n"
    "Send logs from ux0:data/InfinityBlade"
    "\x00\x4a\x16\x06\xd2\x0b\x00\x78\x1e\x00\x00\x00\x78\x1e\x00\x00\x00\x78\x1e\x00\x00\x00\x78\x1e"
    "\x00\x00\x00\x78\x1e\x00\x00\x00\x78\x1e\x00\x00\x00\x78\x1e\x00\x00\x00\x78\x1e\x00\x00\x00\x78"
    "\x1e\x00\x00\x00\x78\x1e\x00\x00\x00\x78\x1e\x00\x00\x00\x78\x1e\x00\x00\x00\x78\x1e\x00\x00";
_Static_assert(sizeof(bug_popup) == 230 + 1, "the script's own length");
static const ios_file_patch patches[] = {
  /* the pause menu's Infinity Blade II icon becomes "Found a bug?": the game's own blue "!" (B_UI.B_SwordHUD, the
   * button that opens what it knows of an opponent) in place of the advert's picture, round, its middle where the
   * icon's was */
  {SG, 0xa0324f, 0x328c, 0x3290},       /* the picture: B_UI.B_Info to B_UI.B_SwordHUD */
  {SG, 0xa032a0, 0x441e0000, 0x4419c000}, /* 632 to 615: its corner and size there */
  {SG, 0xa032bc, 0x43c78000, 0x4449c000}, /* 399 to 807 */
  {SG, 0xa032d8, 0x42e40000, 0x43080000}, /* 114 to 136 */
  {SG, 0xa032f4, 0x42e40000, 0x43080000}, /* 114 to 136 */
  {SG, 0xa03334, 0xc2a00000, 0xc2b69687}, /* -80 to -91.294: Top and Height, of the 640 the game's menus are laid out on: 64 pixels */
  {SG, 0xa0336c, 0x42800000, 0x42969687}, /* 64 to 75.294: high on the Vita's 544, as wide */
  {.file = SG, .at = 0x1d2496, .old = 0x7a018c07, .longer = bug_popup, .n = 230}, /* its press: the message */
  /* no "rate this game" and no adverts for the other games and the books, which came up by themselves before the
   * title from the second bloodline on: SwordPC.OpenTitleMenu's jump past them is always taken (its bytecode's
   * "jump if not" becomes "jump") */
  {SG, 0x1e10b8, 0x82049307, 0x82049306},
  TUTORIAL_BUTTON_PATCHES
};

/* what the port reads of the 1.4.3 app: 527 files, 974 MB; the iPad's movie and pictures, the icons and the code
 * signature stay in the IPA (the same files as tools/send_data.py) */
static const char *const ipa_needs[] = {
  "Info.plist", "IPhoneTOC*.txt", "CookedIPhone/", "Engine/", "*.mp3",
  "Default.m4v", "Default.png", "Default-568h@2x.png", "Default-Landscape.png",
  "LoadingImage.png", "MapLoad.png", "IB-logo_final.png", NULL,
};
static const char *const must_have[] = {
  "Info.plist", "IPhoneTOC.txt", "CookedIPhone/SwordGame.xxx", "Default.png", NULL,
};

static const ios_port infinity_blade = {
  .title = "Infinity Blade",
  .data_dir = "ux0:data/InfinityBlade",
  .ipa_name = "InfinityBlade.ipa",
  .bundle_id = "com.chairentertainment.birthright",
  .version = "1.4.3",
  .ipa_needs = ipa_needs,
  .must_have = must_have,
  .app_dir = "Payload/SwordGame.app",
  .exe_name = "SwordGame",
  /* the executable isn't PIE: its pointers to move, made by
   * iOSLoader/tools/make_rebase.py with tools/rebase_baseline.json */
  .rebase = "app0:rebase_1.4.3.bin",
  .quiet_classes = quiet,
  /* "PS Vita port by rodi - v<version>" on the game's start-up picture (port rule), made with its own menu
   * font by tools/make_credit.py, which also works out where it goes */
  .credit = "app0:credit.png",
  .credit_on = "Default.png",
  .credit_x = CREDIT_X,
  .credit_y = CREDIT_Y,
  .buttons = buttons,
  .n_buttons = sizeof(buttons) / sizeof(buttons[0]),
  .swipe_stick = IOS_LEFT_STICK, /* slashes */
  .look_stick = IOS_RIGHT_STICK, /* looks around: the game's LookZone and ChoiceZone (full-screen drags) */
  .settings_file = "CookedIPhone/Coalesced_",
  .settings = settings,
  .n_settings = sizeof(settings) / sizeof(settings[0]),
  .texts = tutorial_texts,
  .n_texts = sizeof(tutorial_texts) / sizeof(tutorial_texts[0]),
  .texts_room = {"Tutorial", "ContentPack_"}, /* the update news, never shown (first_defaults) */
  .vsync_interval = 1, /* 60 a second, a new frame every screen refresh */
  /* the game's own profile for the iPhone 4S (the device it's told it runs on) asks for anti-aliasing
   * (MobileEnableMSAA=True): the Vita's GPU does it in hardware */
  .msaa = 4,
  .pause_x = 480, /* PauseGameZone, in every one of the game's play screens */
  .pause_y = 20,
  /* the buttons and the pause tap go where the game's own zones are now (controls.c) */
  .after_load = ib_controls_install,
  .poll = ib_controls_poll,
  .button_spot = ib_button_spot,
  .pause_spot = ib_pause_spot,
  .look_spot = ib_look_spot, /* a small push of the look stick taps nothing */
  .draw_area = ib_draw_area, /* the left stick draws spells' symbols */
  .paused = ib_paused,
  .busy = ib_busy,
  .sticks_rest = ib_sticks_rest, /* the left stick only where there is something to slash or draw */
  .tap = ib_menus_tap,       /* the D-pad in the menus (menus.c) */
  .sign = "app0:start.png", /* the START button on the game's title (tools/make_start_button.py) */
  .sign_at = ib_menus_start,
  .finger = ib_menus_finger, /* a tap moves the menus' highlight */
  .frame_at = ib_menus_frame,
  .frame_color = 0xff9514, /* the game's orange, as its lit words show (menus.c) */
  .file_patches = patches,
  .n_file_patches = sizeof(patches) / sizeof(patches[0]),
  .trophies = PORT_TROPHIES, /* the game's achievements (achievements.c); 61-64 are online ones, left out */
  .n_trophies = 60,
  .defaults = first_defaults,
  .n_defaults = sizeof(first_defaults) / sizeof(first_defaults[0]),
  .turn = updater_turn, /* new versions from GitHub (updater.c) */
};

/* the tutorials about the menus show the button that confirms there (controls.c): the circle where the Vita's own menus
 * use it, as in Japan */
static void confirm_picture(void) {
  SceAppUtilInitParam ip;
  SceAppUtilBootParam bp;
  memset(&ip, 0, sizeof(ip));
  memset(&bp, 0, sizeof(bp));
  sceAppUtilInit(&ip, &bp);
  int enter = SCE_SYSTEM_PARAM_ENTER_BUTTON_CROSS;
  if (sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &enter) < 0 ||
      enter != SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE)
    return;
  for (size_t i = 0; i < sizeof(tutorial_texts) / sizeof(tutorial_texts[0]); i++)
    if (!strcmp(tutorial_texts[i].value, TUTORIAL_CONFIRM_CROSS))
      tutorial_texts[i].value = TUTORIAL_CONFIRM_CIRCLE;
}
int main(void) {
  confirm_picture();
  ios_run(&infinity_blade);
}
