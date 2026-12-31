/* SPDX-License-Identifier: GPL-2.0-or-later */
/* YP3 keys: Up ("M"), Down, Left, Right, centre (Select). On every screen:
 * Left back / Right in, Up/Down move (volume on playing screens), Select the
 * main action, hold Select the screen's menu, hold Up a second action where
 * Up does not scroll, Up+Left home (main menu, or cancel on prompts), hold
 * Left back where Left already acts.
 * The TS17 and the YP3-V use it too: their volume keys (BUTTON_VOL_UP/DOWN)
 * change the volume in lists, Now Playing and FM radio, and a tap of their
 * on/off key (BUTTON_POWER) is Home as well.
 * The YP4 and M7 have a Menu key (its tap is Home) and a Back key.
 * The YP3-C has no Up and Down: its own short tables come first (below). */
#include "config.h"
#include "action.h"
#include "button.h"
#if defined(HAVE_KEY_TEXT) && !defined(TS17_LARK)
#include "board-yp3.h"
#endif

#ifdef BUTTON_POWER
/* A board with an on/off key of its own (the TS17, the YP3-V; the YP3's is
 * its centre, Select): a tap does Up+Left's job, on release, so a hold
 * never goes home first (held, on/off still powers off). The TS17 can't
 * press Up+Left at all: its ring and centre share one ladder, which reads
 * one key at a time. */
#define ON_OFF_TAP(action) { action, BUTTON_POWER|BUTTON_REL, BUTTON_POWER },
#elif defined(BUTTON_MENU)
/* The YP4's and M7's Menu key does it: the M7's touch keys report one key
 * at a time, so no Up+Left */
#define ON_OFF_TAP(action) { action, BUTTON_MENU|BUTTON_REL, BUTTON_MENU },
#else
#define ON_OFF_TAP(action)
#endif
#ifdef BUTTON_BACK
#define BACK_TAP(action) { action, BUTTON_BACK|BUTTON_REL, BUTTON_BACK },
#else
#define BACK_TAP(action)
#endif

static const struct button_mapping standard[] = {
    { ACTION_STD_PREV, BUTTON_UP, BUTTON_NONE },
    { ACTION_STD_PREVREPEAT, BUTTON_UP|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_STD_NEXT, BUTTON_DOWN, BUTTON_NONE },
    { ACTION_STD_NEXTREPEAT, BUTTON_DOWN|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_STD_OK, BUTTON_SELECT|BUTTON_REL, BUTTON_SELECT },
    { ACTION_STD_OK, BUTTON_RIGHT, BUTTON_NONE },
    { ACTION_STD_CANCEL, BUTTON_LEFT|BUTTON_REL, BUTTON_LEFT },
    { ACTION_STD_CONTEXT, BUTTON_SELECT|BUTTON_REPEAT, BUTTON_SELECT },
    BACK_TAP(ACTION_STD_CANCEL)
    LAST_ITEM_IN_LIST
};
/* Browser, lists and menus: Up+Left goes home (main menu). */
static const struct button_mapping lists[] = {
    { ACTION_STD_MENU, BUTTON_UP|BUTTON_LEFT, BUTTON_NONE },
    ON_OFF_TAP(ACTION_STD_MENU)
#ifdef HAVE_VOLUME_IN_LIST
    { ACTION_LIST_VOLUP, BUTTON_VOL_UP, BUTTON_NONE },
    { ACTION_LIST_VOLUP, BUTTON_VOL_UP|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_LIST_VOLDOWN, BUTTON_VOL_DOWN, BUTTON_NONE },
    { ACTION_LIST_VOLDOWN, BUTTON_VOL_DOWN|BUTTON_REPEAT, BUTTON_NONE },
#endif
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
};
/* Now Playing: Up acts on release, so that Select joining it makes a chord,
 * and held it repeats the volume. Select + Up goes back to the files and
 * Select + Down stops; a chord ends no tap or hold of Select, whose entries
 * need Select alone before. The TS17's ladder reads one key at a time, so it
 * has neither chord, and no Stop. The YP3-V's Select and Up share a ladder
 * too, so its Power key makes both chords (and a chord ends no tap of it). */
static const struct button_mapping wps[] = {
    { ACTION_WPS_PLAY, BUTTON_SELECT|BUTTON_REL, BUTTON_SELECT },
    { ACTION_WPS_CONTEXT, BUTTON_SELECT|BUTTON_REPEAT, BUTTON_SELECT },
    { ACTION_WPS_SKIPPREV, BUTTON_LEFT|BUTTON_REL, BUTTON_LEFT },
    { ACTION_WPS_SKIPNEXT, BUTTON_RIGHT|BUTTON_REL, BUTTON_RIGHT },
    { ACTION_WPS_SEEKBACK, BUTTON_LEFT|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_WPS_SEEKFWD, BUTTON_RIGHT|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_WPS_STOPSEEK, BUTTON_LEFT|BUTTON_REL, BUTTON_LEFT|BUTTON_REPEAT },
    { ACTION_WPS_STOPSEEK, BUTTON_RIGHT|BUTTON_REL,
                           BUTTON_RIGHT|BUTTON_REPEAT },
    { ACTION_WPS_VOLUP, BUTTON_UP|BUTTON_REL, BUTTON_UP },
    { ACTION_WPS_VOLUP, BUTTON_UP|BUTTON_REPEAT, BUTTON_NONE },
#ifndef TS17_LARK
    { ACTION_WPS_BROWSE, BUTTON_SELECT|BUTTON_UP, BUTTON_NONE },
    { ACTION_WPS_STOP, BUTTON_SELECT|BUTTON_DOWN, BUTTON_NONE },
#ifdef BUTTON_POWER
    { ACTION_WPS_BROWSE, BUTTON_POWER|BUTTON_UP, BUTTON_NONE },
    { ACTION_WPS_STOP, BUTTON_POWER|BUTTON_DOWN, BUTTON_NONE },
#endif
#endif
    { ACTION_WPS_VOLDOWN, BUTTON_DOWN, BUTTON_NONE },
    { ACTION_WPS_VOLDOWN, BUTTON_DOWN|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_WPS_MENU, BUTTON_UP|BUTTON_LEFT, BUTTON_NONE },
    ON_OFF_TAP(ACTION_WPS_MENU)
    BACK_TAP(ACTION_WPS_BROWSE)
#ifdef BUTTON_BACK
    { ACTION_WPS_STOP, BUTTON_BACK|BUTTON_REPEAT, BUTTON_BACK },
#endif
#ifdef BUTTON_VOL_UP
    { ACTION_WPS_VOLUP, BUTTON_VOL_UP, BUTTON_NONE },
    { ACTION_WPS_VOLUP, BUTTON_VOL_UP|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_WPS_VOLDOWN, BUTTON_VOL_DOWN, BUTTON_NONE },
    { ACTION_WPS_VOLDOWN, BUTTON_VOL_DOWN|BUTTON_REPEAT, BUTTON_NONE },
#endif
    LAST_ITEM_IN_LIST
};
/* Option values: Up/Down change it. */
static const struct button_mapping settings[] = {
    { ACTION_SETTINGS_INC, BUTTON_UP, BUTTON_NONE },
    { ACTION_SETTINGS_INCREPEAT, BUTTON_UP|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_SETTINGS_DEC, BUTTON_DOWN, BUTTON_NONE },
    { ACTION_SETTINGS_DECREPEAT, BUTTON_DOWN|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_STD_CANCEL, BUTTON_UP|BUTTON_LEFT, BUTTON_NONE },
    ON_OFF_TAP(ACTION_STD_CANCEL)
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
};
#ifdef HAVE_RECORDING
/* Recording: Left/Right change the selected value, so hold Left is back;
 * Up moves on release so that holding it starts a new file. */
static const struct button_mapping recscreen[] = {
    { ACTION_REC_PAUSE, BUTTON_SELECT|BUTTON_REL, BUTTON_SELECT },
    { ACTION_STD_MENU, BUTTON_SELECT|BUTTON_REPEAT, BUTTON_SELECT },
    { ACTION_STD_PREV, BUTTON_UP|BUTTON_REL, BUTTON_UP },
    { ACTION_REC_NEWFILE, BUTTON_UP|BUTTON_REPEAT, BUTTON_UP },
    { ACTION_NONE, BUTTON_UP, BUTTON_NONE },
    { ACTION_SETTINGS_INC, BUTTON_RIGHT, BUTTON_NONE },
    { ACTION_SETTINGS_INCREPEAT, BUTTON_RIGHT|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_SETTINGS_DEC, BUTTON_LEFT|BUTTON_REL, BUTTON_LEFT },
    { ACTION_STD_CANCEL, BUTTON_LEFT|BUTTON_REPEAT, BUTTON_LEFT },
    { ACTION_NONE, BUTTON_LEFT, BUTTON_NONE },
    { ACTION_STD_CANCEL, BUTTON_UP|BUTTON_LEFT, BUTTON_NONE },
    ON_OFF_TAP(ACTION_STD_CANCEL)
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
};
#endif
/* Colour chooser, equaliser, record trigger: Left/Right change the value,
 * Up/Down choose the field. */
static const struct button_mapping values[] = {
    { ACTION_SETTINGS_INC, BUTTON_RIGHT, BUTTON_NONE },
    { ACTION_SETTINGS_INCREPEAT, BUTTON_RIGHT|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_SETTINGS_DEC, BUTTON_LEFT|BUTTON_REL, BUTTON_LEFT },
    { ACTION_STD_CANCEL, BUTTON_LEFT|BUTTON_REPEAT, BUTTON_LEFT },
    { ACTION_NONE, BUTTON_LEFT, BUTTON_NONE },
    { ACTION_STD_CANCEL, BUTTON_UP|BUTTON_LEFT, BUTTON_NONE },
    ON_OFF_TAP(ACTION_STD_CANCEL)
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
};
/* Set time/date: the fields sit side by side, so Left/Right move between
 * them and Up/Down change the number. */
static const struct button_mapping settime[] = {
    { ACTION_SETTINGS_INC, BUTTON_UP, BUTTON_NONE },
    { ACTION_SETTINGS_INCREPEAT, BUTTON_UP|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_SETTINGS_DEC, BUTTON_DOWN, BUTTON_NONE },
    { ACTION_SETTINGS_DECREPEAT, BUTTON_DOWN|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_STD_NEXT, BUTTON_RIGHT, BUTTON_NONE },
    { ACTION_STD_PREV, BUTTON_LEFT|BUTTON_REL, BUTTON_LEFT },
    { ACTION_STD_CANCEL, BUTTON_LEFT|BUTTON_REPEAT, BUTTON_LEFT },
    { ACTION_NONE, BUTTON_LEFT, BUTTON_NONE },
    { ACTION_STD_CANCEL, BUTTON_UP|BUTTON_LEFT, BUTTON_NONE },
    ON_OFF_TAP(ACTION_STD_CANCEL)
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
};
#if CONFIG_TUNER
/* FM radio works like Now Playing; leaving keeps the radio playing. */
static const struct button_mapping fm[] = {
    { ACTION_FM_PLAY, BUTTON_SELECT|BUTTON_REL, BUTTON_SELECT },
    { ACTION_FM_MENU, BUTTON_SELECT|BUTTON_REPEAT, BUTTON_SELECT },
    { ACTION_STD_PREV, BUTTON_LEFT|BUTTON_REL, BUTTON_LEFT },
    { ACTION_STD_NEXT, BUTTON_RIGHT|BUTTON_REL, BUTTON_RIGHT },
    { ACTION_STD_PREVREPEAT, BUTTON_LEFT|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_STD_NEXTREPEAT, BUTTON_RIGHT|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_SETTINGS_INC, BUTTON_UP|BUTTON_REL, BUTTON_UP },
    { ACTION_FM_STOP, BUTTON_UP|BUTTON_REPEAT, BUTTON_UP },
    { ACTION_SETTINGS_DEC, BUTTON_DOWN, BUTTON_NONE },
    { ACTION_SETTINGS_DECREPEAT, BUTTON_DOWN|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_FM_EXIT, BUTTON_UP|BUTTON_LEFT, BUTTON_NONE },
    ON_OFF_TAP(ACTION_FM_EXIT)
    BACK_TAP(ACTION_FM_EXIT)
#ifdef BUTTON_VOL_UP
    { ACTION_SETTINGS_INC, BUTTON_VOL_UP, BUTTON_NONE },
    { ACTION_SETTINGS_INCREPEAT, BUTTON_VOL_UP|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_SETTINGS_DEC, BUTTON_VOL_DOWN, BUTTON_NONE },
    { ACTION_SETTINGS_DECREPEAT, BUTTON_VOL_DOWN|BUTTON_REPEAT, BUTTON_NONE },
#endif
    LAST_ITEM_IN_LIST
};
#endif
/* Keyboard: the d-pad moves, Select types, hold Select is done, hold Right
 * deletes, hold Up shows more characters, hold Left or Up+Left cancels. */
static const struct button_mapping keyboard[] = {
    { ACTION_KBD_UP, BUTTON_UP|BUTTON_REL, BUTTON_UP },
    { ACTION_KBD_PAGE_FLIP, BUTTON_UP|BUTTON_REPEAT, BUTTON_UP },
    { ACTION_KBD_DOWN, BUTTON_DOWN, BUTTON_NONE },
    { ACTION_KBD_DOWN, BUTTON_DOWN|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_KBD_LEFT, BUTTON_LEFT|BUTTON_REL, BUTTON_LEFT },
    { ACTION_KBD_ABORT, BUTTON_LEFT|BUTTON_REPEAT, BUTTON_LEFT },
    { ACTION_KBD_RIGHT, BUTTON_RIGHT|BUTTON_REL, BUTTON_RIGHT },
    { ACTION_KBD_BACKSPACE, BUTTON_RIGHT|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_KBD_SELECT, BUTTON_SELECT|BUTTON_REL, BUTTON_SELECT },
    { ACTION_KBD_DONE, BUTTON_SELECT|BUTTON_REPEAT, BUTTON_SELECT },
    { ACTION_KBD_ABORT, BUTTON_UP|BUTTON_LEFT, BUTTON_NONE },
    ON_OFF_TAP(ACTION_KBD_ABORT)
    BACK_TAP(ACTION_KBD_ABORT)
#ifdef BUTTON_BACK
    { ACTION_KBD_ABORT, BUTTON_BACK|BUTTON_REPEAT, BUTTON_BACK },
#endif
    LAST_ITEM_IN_LIST
};
/* Yes/no: Select is yes; any other key (Up+Left too) is no. */
static const struct button_mapping yesno[] = {
    { ACTION_YESNO_ACCEPT, BUTTON_SELECT, BUTTON_NONE },
    { ACTION_STD_CANCEL, BUTTON_UP|BUTTON_LEFT, BUTTON_NONE },
    ON_OFF_TAP(ACTION_STD_CANCEL)
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
};
#ifdef HAVE_PITCHCONTROL
/* Pitch: as on the Sansa Clip, but Left is Back (no Home or Power key):
 * tapped it leaves, held it slows a timestretch, so it does not nudge. */
static const struct button_mapping pitchscreen[] = {
    { ACTION_PS_INC_SMALL, BUTTON_UP, BUTTON_NONE },
    { ACTION_PS_INC_BIG, BUTTON_UP|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_PS_DEC_SMALL, BUTTON_DOWN, BUTTON_NONE },
    { ACTION_PS_DEC_BIG, BUTTON_DOWN|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_PS_NUDGE_RIGHT, BUTTON_RIGHT, BUTTON_NONE },
    { ACTION_PS_NUDGE_RIGHTOFF, BUTTON_RIGHT|BUTTON_REL, BUTTON_NONE },
    { ACTION_PS_FASTER, BUTTON_RIGHT|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_PS_EXIT, BUTTON_LEFT|BUTTON_REL, BUTTON_LEFT },
    { ACTION_PS_SLOWER, BUTTON_LEFT|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_PS_TOGGLE_MODE, BUTTON_SELECT|BUTTON_REL, BUTTON_SELECT },
    { ACTION_PS_RESET, BUTTON_SELECT|BUTTON_REPEAT, BUTTON_SELECT },
    { ACTION_PS_EXIT, BUTTON_UP|BUTTON_LEFT, BUTTON_NONE },
    ON_OFF_TAP(ACTION_PS_EXIT)
    BACK_TAP(ACTION_PS_EXIT)
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
};
#endif
#if defined(HAVE_KEY_TEXT) && !defined(TS17_LARK)
/* YP3-C (board-yp3.h): Left, Right, Vol+, Vol-, the centre and M, which
 * reports as BUTTON_POWER. Left and Right move in lists, M goes back, held
 * it goes home. Where a screen has four directions Vol+ and Vol- are up and
 * down. Each table holds what differs and goes on in the common one, whose
 * number here is CONTEXT_CUSTOM with the context's. In plugins the driver
 * turns the volume keys into Up and Down and M into Select+Up (held: Up+Left).
 * Swap these two to turn the lists around: */
#define YP3C_PREV   BUTTON_LEFT
#define YP3C_NEXT   BUTTON_RIGHT
#define YP3C_M      BUTTON_POWER
#define COMMON(context) LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_CUSTOM|(context))
#define PREV_KEY(key) \
    { ACTION_STD_PREV, key, BUTTON_NONE }, \
    { ACTION_STD_PREVREPEAT, (key)|BUTTON_REPEAT, BUTTON_NONE }
#define NEXT_KEY(key) \
    { ACTION_STD_NEXT, key, BUTTON_NONE }, \
    { ACTION_STD_NEXTREPEAT, (key)|BUTTON_REPEAT, BUTTON_NONE }

static const struct button_mapping yp3c_standard[] = {
    PREV_KEY(YP3C_PREV),
    NEXT_KEY(YP3C_NEXT),
    PREV_KEY(BUTTON_VOL_UP),
    NEXT_KEY(BUTTON_VOL_DOWN),
    PREV_KEY(BUTTON_UP),            /* Vol+ and Vol- in plugins */
    NEXT_KEY(BUTTON_DOWN),
    { ACTION_STD_CANCEL, YP3C_M|BUTTON_REL, YP3C_M },
    { ACTION_STD_CANCEL, BUTTON_SELECT|BUTTON_UP, BUTTON_NONE },
    { ACTION_STD_OK, BUTTON_SELECT|BUTTON_REL, BUTTON_SELECT },
    { ACTION_STD_CONTEXT, BUTTON_SELECT|BUTTON_REPEAT, BUTTON_SELECT },
    LAST_ITEM_IN_LIST
};
static const struct button_mapping yp3c_lists[] = {
    { ACTION_STD_CANCEL, YP3C_M|BUTTON_REL, YP3C_M },
    { ACTION_STD_MENU, YP3C_M|BUTTON_REPEAT, YP3C_M },
    COMMON(CONTEXT_LIST)
};
static const struct button_mapping yp3c_wps[] = {
    { ACTION_WPS_BROWSE, YP3C_M|BUTTON_REL, YP3C_M },
    { ACTION_WPS_MENU, YP3C_M|BUTTON_REPEAT, YP3C_M },
    { ACTION_WPS_STOP, BUTTON_SELECT|BUTTON_VOL_DOWN, BUTTON_NONE },
    COMMON(CONTEXT_WPS)
};
#if CONFIG_TUNER
static const struct button_mapping yp3c_fm[] = {
    { ACTION_FM_EXIT, YP3C_M|BUTTON_REPEAT, YP3C_M },
    COMMON(CONTEXT_FM)
};
#endif
#ifdef HAVE_RECORDING
static const struct button_mapping yp3c_recscreen[] = {
    { ACTION_STD_PREV, BUTTON_VOL_UP|BUTTON_REL, BUTTON_VOL_UP },
    { ACTION_REC_NEWFILE, BUTTON_VOL_UP|BUTTON_REPEAT, BUTTON_VOL_UP },
    { ACTION_NONE, BUTTON_VOL_UP, BUTTON_NONE },
    COMMON(CONTEXT_RECSCREEN)
};
#endif
static const struct button_mapping yp3c_settime[] = {
    { ACTION_SETTINGS_INC, BUTTON_VOL_UP, BUTTON_NONE },
    { ACTION_SETTINGS_INCREPEAT, BUTTON_VOL_UP|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_SETTINGS_DEC, BUTTON_VOL_DOWN, BUTTON_NONE },
    { ACTION_SETTINGS_DECREPEAT, BUTTON_VOL_DOWN|BUTTON_REPEAT, BUTTON_NONE },
    COMMON(CONTEXT_SETTINGS_TIME)
};
static const struct button_mapping yp3c_keyboard[] = {
    { ACTION_KBD_UP, BUTTON_VOL_UP|BUTTON_REL, BUTTON_VOL_UP },
    { ACTION_KBD_PAGE_FLIP, BUTTON_VOL_UP|BUTTON_REPEAT, BUTTON_VOL_UP },
    { ACTION_KBD_DOWN, BUTTON_VOL_DOWN, BUTTON_NONE },
    { ACTION_KBD_DOWN, BUTTON_VOL_DOWN|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_KBD_ABORT, BUTTON_SELECT|BUTTON_UP, BUTTON_NONE },
    COMMON(CONTEXT_KEYBOARD)
};
#ifdef HAVE_PITCHCONTROL
static const struct button_mapping yp3c_pitchscreen[] = {
    { ACTION_PS_INC_SMALL, BUTTON_VOL_UP, BUTTON_NONE },
    { ACTION_PS_INC_BIG, BUTTON_VOL_UP|BUTTON_REPEAT, BUTTON_NONE },
    { ACTION_PS_DEC_SMALL, BUTTON_VOL_DOWN, BUTTON_NONE },
    { ACTION_PS_DEC_BIG, BUTTON_VOL_DOWN|BUTTON_REPEAT, BUTTON_NONE },
    COMMON(CONTEXT_PITCHSCREEN)
};
#endif

/* The YP3-C's table for the context, or NULL for the common one */
static const struct button_mapping *yp3c_mapping(int context)
{
    switch (context) {
    case CONTEXT_WPS: return yp3c_wps;
    case CONTEXT_TREE:
    case CONTEXT_LIST:
    case CONTEXT_MAINMENU: return yp3c_lists;
    case CONTEXT_KEYBOARD: return yp3c_keyboard;
    case CONTEXT_SETTINGS_TIME: return yp3c_settime;
#ifdef HAVE_PITCHCONTROL
    case CONTEXT_PITCHSCREEN: return yp3c_pitchscreen;
#endif
#if CONFIG_TUNER
    case CONTEXT_FM: return yp3c_fm;
#endif
#ifdef HAVE_RECORDING
    case CONTEXT_RECSCREEN: return yp3c_recscreen;
#endif
    case CONTEXT_SETTINGS:
    case CONTEXT_YESNOSCREEN:
    case CONTEXT_SETTINGS_EQ:
    case CONTEXT_SETTINGS_COLOURCHOOSER:
    case CONTEXT_SETTINGS_RECTRIGGER: return NULL;
    default: return yp3c_standard;
    }
}
#endif

const struct button_mapping *get_context_mapping(int context)
{
#if defined(HAVE_KEY_TEXT) && !defined(TS17_LARK)
    if (yp3_board() == YP3_BOARD_YP3C) {
        if (!(context & CONTEXT_CUSTOM)) {
            const struct button_mapping *own =
                yp3c_mapping(context & ~CONTEXT_LOCKED);
            if (own)
                return own;
        }
        context &= ~CONTEXT_CUSTOM;
    }
#endif
    switch (context & ~CONTEXT_LOCKED) {
    case CONTEXT_WPS: return wps;
    case CONTEXT_SETTINGS: return settings;
    case CONTEXT_YESNOSCREEN: return yesno;
    case CONTEXT_TREE:
    case CONTEXT_LIST:
    case CONTEXT_MAINMENU: return lists;
    case CONTEXT_KEYBOARD: return keyboard;
    case CONTEXT_SETTINGS_TIME: return settime;
#ifdef HAVE_PITCHCONTROL
    case CONTEXT_PITCHSCREEN: return pitchscreen;
#endif
    case CONTEXT_SETTINGS_EQ:
    case CONTEXT_SETTINGS_COLOURCHOOSER:
    case CONTEXT_SETTINGS_RECTRIGGER: return values;
#if CONFIG_TUNER
    case CONTEXT_FM: return fm;
#endif
#ifdef HAVE_RECORDING
    case CONTEXT_RECSCREEN: return recscreen;
#endif
    default: return standard;
    }
}

#ifdef HAVE_KEY_TEXT
const char *key_text(enum key_text what)
{
#ifdef TS17_LARK
    /* Home is ON_OFF_TAP; held ~2 s it powers off */
    switch (what) {
    case KEY_TEXT_HOME:
        return "on/off (a short tap)";
#ifdef HAVE_WELCOME
    case KEY_TEXT_WELCOME:
        return "Home is a tap of the on/off button (held, it powers off).";
    case KEY_TEXT_HOME_NAMED:
        return "tap on/off";
#endif
    case KEY_TEXT_MENU:     /* its plugins have their own chords */
        break;
    }
#else
    /* the YP3-S's Up + Right reaches us as Up + Left (button-yp3.c); the
     * YP3-V's Home is a tap of its Power key (ON_OFF_TAP), held 3 s it
     * powers off (Up + Left works there too) */
    bool yp3s = yp3_board() == YP3_BOARD_YP3S;
    /* wps[]'s ACTION_WPS_BROWSE, in lines that fit 128 pixels */
#define FILES_CHORD_TEXT(key) \
    "In Now Playing,\n" key " + Up goes back\nto your files."

    if (yp3_board() == YP3_BOARD_YP3V) {
        switch (what) {
        case KEY_TEXT_HOME:
            return "Power (a short tap)";
        case KEY_TEXT_WELCOME:
            return "Home is a tap of Power (held, it powers off).\n"
                   FILES_CHORD_TEXT("Power");
        case KEY_TEXT_HOME_NAMED:
            return "tap Power";
        case KEY_TEXT_MENU:     /* button-yp3.c, while a plugin runs */
            return "Vol+";
        }
        return "";
    }
    if (yp3_board() == YP3_BOARD_YP3C) {
        switch (what) {
        case KEY_TEXT_HOME:
            return "M (held)";
        case KEY_TEXT_WELCOME:
            return "Home is M, held. A tap goes back.\n"
                   "In apps and games, Vol+ and Vol- are up and down.";
        case KEY_TEXT_HOME_NAMED:
            return "hold M";
        case KEY_TEXT_MENU:     /* button-yp3.c, while a plugin runs */
            return "M";
        }
        return "";
    }
    switch (what) {
    case KEY_TEXT_HOME:
    case KEY_TEXT_HOME_NAMED:
        return yp3s ? "Up + Right" : "Up + Left";
    case KEY_TEXT_WELCOME:
        return yp3s ? "Home is Up + Right.\n" FILES_CHORD_TEXT("Select")
                    : "Home is Up + Left.\n" FILES_CHORD_TEXT("Select");
    case KEY_TEXT_MENU:
        break;
    }
#endif
    return "";
}
#endif
