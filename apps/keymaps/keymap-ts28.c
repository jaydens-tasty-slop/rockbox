/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * TS28 keymap: the six keys beside the touchscreen (button-target.h). Touch
 * does most of the work; the keys do what their labels say everywhere:
 *   Back       back (hold: the main menu)
 *   Play       play/pause in Now Playing, select in lists (hold: stop)
 *   M          the context menu (hold: the quick screen)
 *   Vol+/Vol-  move in lists; in Now Playing a press skips, a hold changes
 *              the volume, as the keys' "skip / volume" labels read
 *   Power      keylock (hold: power off, POWEROFF_BUTTON)
 * The radio follows Now Playing: Play mutes (hold: radio off), a volume
 * press tunes or steps a preset, a hold changes the volume, M its menu
 * (hold: the presets), Back leaves it playing. Recording: Play starts or
 * pauses (hold: stop), the volume keys change the line touched (volume
 * first), M the settings (hold: a new file), Back stops, then leaves.
 * The keyboard is tapped (OK, Del, Cancel under it); by keys the volume
 * keys move along a row (hold: up and down), Play picks (hold: OK), M
 * flips the page, Back deletes (hold: cancel).
 */

#include "config.h"
#include "action.h"
#include "button.h"
#include "settings.h"

/* {Action Code,    Button code,    Prereq button code } */

#if defined(YP3_VARIANT_T28M) || defined(D30_SL6806)
/* The T28M's and the D30's one Power key sends BUTTON_BACK (button-target.h):
 * its tap is the TS28's Power, keylock with the screen out, in place of each
 * context's Back (last in the table: of two exact matches the last wins,
 * action.c); held it stays Home, then power-off. Back is the swipe in from the
 * left (in vanilla the list title's tap); plugins that read buttons keep Power
 * as their Back. */
#define POWER_TAP \
    {ACTION_STD_KEYLOCK,        BUTTON_BACK|BUTTON_REL,             BUTTON_BACK},
#else
#define POWER_TAP
#endif

static const struct button_mapping button_context_standard[] = {
    {ACTION_STD_PREV,           BUTTON_VOL_UP,                      BUTTON_NONE},
    {ACTION_STD_PREVREPEAT,     BUTTON_VOL_UP|BUTTON_REPEAT,        BUTTON_NONE},
    {ACTION_STD_NEXT,           BUTTON_VOL_DOWN,                    BUTTON_NONE},
    {ACTION_STD_NEXTREPEAT,     BUTTON_VOL_DOWN|BUTTON_REPEAT,      BUTTON_NONE},
    {ACTION_STD_OK,             BUTTON_PLAY|BUTTON_REL,             BUTTON_PLAY},
    {ACTION_STD_CANCEL,         BUTTON_BACK|BUTTON_REL,             BUTTON_BACK},
    {ACTION_STD_MENU,           BUTTON_BACK|BUTTON_REPEAT,          BUTTON_BACK},
    {ACTION_STD_CONTEXT,        BUTTON_MENU|BUTTON_REL,             BUTTON_MENU},
    {ACTION_STD_QUICKSCREEN,    BUTTON_MENU|BUTTON_REPEAT,          BUTTON_MENU},
    {ACTION_STD_KEYLOCK,        BUTTON_POWER|BUTTON_REL,            BUTTON_POWER},
    POWER_TAP
    LAST_ITEM_IN_LIST
}; /* button_context_standard */

static const struct button_mapping button_context_wps[] = {
    {ACTION_WPS_PLAY,           BUTTON_PLAY|BUTTON_REL,             BUTTON_PLAY},
    {ACTION_WPS_STOP,           BUTTON_PLAY|BUTTON_REPEAT,          BUTTON_PLAY},
    {ACTION_WPS_SKIPNEXT,       BUTTON_VOL_UP|BUTTON_REL,           BUTTON_VOL_UP},
    {ACTION_WPS_SKIPPREV,       BUTTON_VOL_DOWN|BUTTON_REL,         BUTTON_VOL_DOWN},
    {ACTION_WPS_VOLUP,          BUTTON_VOL_UP|BUTTON_REPEAT,        BUTTON_NONE},
    {ACTION_WPS_VOLDOWN,        BUTTON_VOL_DOWN|BUTTON_REPEAT,      BUTTON_NONE},
    {ACTION_WPS_BROWSE,         BUTTON_BACK|BUTTON_REL,             BUTTON_BACK},
    {ACTION_WPS_MENU,           BUTTON_BACK|BUTTON_REPEAT,          BUTTON_BACK},
    {ACTION_WPS_CONTEXT,        BUTTON_MENU|BUTTON_REL,             BUTTON_MENU},
    {ACTION_WPS_QUICKSCREEN,    BUTTON_MENU|BUTTON_REPEAT,          BUTTON_MENU},
    {ACTION_STD_KEYLOCK,        BUTTON_POWER|BUTTON_REL,            BUTTON_POWER},
    POWER_TAP
    LAST_ITEM_IN_LIST
}; /* button_context_wps */

static const struct button_mapping button_context_list[] = {
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
}; /* button_context_list */

static const struct button_mapping button_context_tree[] = {
    {ACTION_TREE_WPS,           BUTTON_PLAY|BUTTON_REPEAT,          BUTTON_PLAY},
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_LIST)
}; /* button_context_tree */

static const struct button_mapping button_context_yesno[] = {
    {ACTION_YESNO_ACCEPT,       BUTTON_PLAY|BUTTON_REL,             BUTTON_PLAY},
    {ACTION_STD_CANCEL,         BUTTON_BACK|BUTTON_REL,             BUTTON_BACK},
    POWER_TAP
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
}; /* button_context_yesno */

#if CONFIG_TUNER
static const struct button_mapping button_context_radio[] = {
    {ACTION_FM_PLAY,            BUTTON_PLAY|BUTTON_REL,             BUTTON_PLAY},
    {ACTION_FM_STOP,            BUTTON_PLAY|BUTTON_REPEAT,          BUTTON_PLAY},
    {ACTION_STD_NEXT,           BUTTON_VOL_UP|BUTTON_REL,           BUTTON_VOL_UP},
    {ACTION_STD_PREV,           BUTTON_VOL_DOWN|BUTTON_REL,         BUTTON_VOL_DOWN},
    {ACTION_SETTINGS_INCREPEAT, BUTTON_VOL_UP|BUTTON_REPEAT,        BUTTON_NONE},
    {ACTION_SETTINGS_DECREPEAT, BUTTON_VOL_DOWN|BUTTON_REPEAT,      BUTTON_NONE},
    {ACTION_FM_MENU,            BUTTON_MENU|BUTTON_REL,             BUTTON_MENU},
    {ACTION_FM_PRESET,          BUTTON_MENU|BUTTON_REPEAT,          BUTTON_MENU},
    {ACTION_FM_EXIT,            BUTTON_BACK|BUTTON_REL,             BUTTON_BACK},
    {ACTION_FM_EXIT,            BUTTON_BACK|BUTTON_REPEAT,          BUTTON_BACK},  /* the main menu */
    {ACTION_STD_KEYLOCK,        BUTTON_POWER|BUTTON_REL,            BUTTON_POWER},
    POWER_TAP
    LAST_ITEM_IN_LIST
}; /* button_context_radio */
#endif

#ifdef HAVE_RECORDING
static const struct button_mapping button_context_recscreen[] = {
    {ACTION_REC_PAUSE,          BUTTON_PLAY|BUTTON_REL,             BUTTON_PLAY},
    {ACTION_STD_CANCEL,         BUTTON_PLAY|BUTTON_REPEAT,          BUTTON_PLAY},
    {ACTION_SETTINGS_INC,       BUTTON_VOL_UP,                      BUTTON_NONE},
    {ACTION_SETTINGS_INCREPEAT, BUTTON_VOL_UP|BUTTON_REPEAT,        BUTTON_NONE},
    {ACTION_SETTINGS_DEC,       BUTTON_VOL_DOWN,                    BUTTON_NONE},
    {ACTION_SETTINGS_DECREPEAT, BUTTON_VOL_DOWN|BUTTON_REPEAT,      BUTTON_NONE},
    {ACTION_STD_MENU,           BUTTON_MENU|BUTTON_REL,             BUTTON_MENU},
    {ACTION_REC_NEWFILE,        BUTTON_MENU|BUTTON_REPEAT,          BUTTON_MENU},
    {ACTION_STD_CANCEL,         BUTTON_BACK|BUTTON_REL,             BUTTON_BACK},
    {ACTION_STD_CANCEL,         BUTTON_BACK|BUTTON_REPEAT,          BUTTON_BACK},  /* the main menu */
    {ACTION_STD_KEYLOCK,        BUTTON_POWER|BUTTON_REL,            BUTTON_POWER},
    POWER_TAP
    LAST_ITEM_IN_LIST
}; /* button_context_recscreen */
#endif

static const struct button_mapping button_context_keyboard[] = {
    {ACTION_KBD_RIGHT,          BUTTON_VOL_UP|BUTTON_REL,           BUTTON_VOL_UP},
    {ACTION_KBD_DOWN,           BUTTON_VOL_UP|BUTTON_REPEAT,        BUTTON_NONE},
    {ACTION_KBD_LEFT,           BUTTON_VOL_DOWN|BUTTON_REL,         BUTTON_VOL_DOWN},
    {ACTION_KBD_UP,             BUTTON_VOL_DOWN|BUTTON_REPEAT,      BUTTON_NONE},
    {ACTION_KBD_SELECT,         BUTTON_PLAY|BUTTON_REL,             BUTTON_PLAY},
    {ACTION_KBD_DONE,           BUTTON_PLAY|BUTTON_REPEAT,          BUTTON_PLAY},
    {ACTION_KBD_PAGE_FLIP,      BUTTON_MENU|BUTTON_REL,             BUTTON_MENU},
    {ACTION_KBD_BACKSPACE,      BUTTON_BACK|BUTTON_REL,             BUTTON_BACK},
#ifdef HAVE_TOUCH_GESTURES
    /* Home, as everywhere (kbd_input() leaves for it, but in a plugin);
     * its Cancel is on the screen, and the swipe in from the left */
    {ACTION_STD_MENU,           BUTTON_BACK|BUTTON_REPEAT,          BUTTON_BACK},
#else
    {ACTION_KBD_ABORT,          BUTTON_BACK|BUTTON_REPEAT,          BUTTON_BACK},
#endif
    {ACTION_STD_KEYLOCK,        BUTTON_POWER|BUTTON_REL,            BUTTON_POWER},
    POWER_TAP
    LAST_ITEM_IN_LIST
}; /* button_context_keyboard */

static const struct button_mapping button_context_settings[] = {
    {ACTION_SETTINGS_INC,       BUTTON_VOL_UP,                      BUTTON_NONE},
    {ACTION_SETTINGS_INCREPEAT, BUTTON_VOL_UP|BUTTON_REPEAT,        BUTTON_NONE},
    {ACTION_SETTINGS_DEC,       BUTTON_VOL_DOWN,                    BUTTON_NONE},
    {ACTION_SETTINGS_DECREPEAT, BUTTON_VOL_DOWN|BUTTON_REPEAT,      BUTTON_NONE},
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
}; /* button_context_settings */

#ifdef HAVE_CONTEXT_JOB
/* While a job shows its progress there is no list to swipe back from, and
 * Power's tap stops it ("POWER to abort") */
static const struct button_mapping button_context_job[] = {
    {ACTION_STD_CANCEL,         BUTTON_BACK|BUTTON_REL,             BUTTON_BACK},
    LAST_ITEM_IN_LIST__NEXTLIST(CONTEXT_STD)
}; /* button_context_job */
#endif

const struct button_mapping* target_get_context_mapping(int context)
{
    switch (context & ~CONTEXT_LOCKED)
    {
        default:
        case CONTEXT_STD:
            return button_context_standard;
        case CONTEXT_WPS:
            return button_context_wps;
        case CONTEXT_TREE:
        case CONTEXT_CUSTOM|CONTEXT_TREE:
            return button_context_tree;
        case CONTEXT_MAINMENU:
        case CONTEXT_BOOKMARKSCREEN:
        case CONTEXT_LIST:
            return button_context_list;
        case CONTEXT_YESNOSCREEN:
            return button_context_yesno;
        case CONTEXT_SETTINGS:
        case CONTEXT_SETTINGS_EQ:
        case CONTEXT_SETTINGS_COLOURCHOOSER:
        case CONTEXT_SETTINGS_TIME:
            return button_context_settings;
        case CONTEXT_KEYBOARD:
            return button_context_keyboard;
#ifdef HAVE_CONTEXT_JOB
        case CONTEXT_JOB:
            return button_context_job;
#endif
#if CONFIG_TUNER
        case CONTEXT_FM:
            return button_context_radio;
#endif
#ifdef HAVE_RECORDING
        case CONTEXT_RECSCREEN:
            return button_context_recscreen;
#endif
    }
}

#ifdef HAVE_KEY_TEXT
const char *key_text(enum key_text what)
{
    switch (what) {
#ifdef HAVE_TOUCH_GESTURES
    case KEY_TEXT_HOME:
        return "a swipe up from the bottom";
#elif defined(YP3_VARIANT_T28M) || defined(D30_SL6806)
    case KEY_TEXT_HOME:     /* ACTION_STD_MENU: Back held, on its Power key */
        return "holding Power";
#else
    case KEY_TEXT_HOME:     /* ACTION_STD_MENU: Back held */
        return "holding Back";
#endif
    case KEY_TEXT_MENU:     /* no stand-in */
        break;
    }
    return "";
}
#endif
