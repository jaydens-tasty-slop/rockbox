/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "button.h"
#include "buttonmap.h"
#include "SDL.h"
#ifdef HAVE_SELECT_POWER_KEY
#include "board-yp3.h"

/* As button-yp3.c: plugin.c turns the hold off while a plugin runs */
static bool in_plugin;
void button_set_power_hold(bool enable)
{
    in_plugin = !enable;
}
#endif
int key_to_button(int key)
{
    switch (key) {
    case SDLK_UP: return BUTTON_UP;
    case SDLK_DOWN: return BUTTON_DOWN;
    case SDLK_LEFT: return BUTTON_LEFT;
    case SDLK_RIGHT: return BUTTON_RIGHT;
    case SDLK_RETURN:
    case SDLK_SPACE: return BUTTON_SELECT;
#ifdef BUTTON_POWER
    case SDLK_INSERT: return BUTTON_POWER;     /* the YP3-V's; a tap is Home */
#endif
#ifdef HAVE_SELECT_POWER_KEY
    case SDLK_PAGEUP:                          /* the YP3-V's volume keys */
        return in_plugin && yp3_board() == YP3_BOARD_YP3V ?
               yp3_plugin_keys(BUTTON_VOL_UP) : BUTTON_VOL_UP;
    case SDLK_PAGEDOWN: return BUTTON_VOL_DOWN;
#endif
    default: return BUTTON_NONE;
    }
}
struct button_map bm[] = {
    { SDLK_UP, 64, 25, 10, "Up" },
    { SDLK_DOWN, 64, 125, 10, "Down" },
    { SDLK_LEFT, 25, 80, 10, "Left" },
    { SDLK_RIGHT, 103, 80, 10, "Right" },
    { SDLK_RETURN, 64, 80, 10, "Center" },
#ifdef BUTTON_POWER
    { SDLK_INSERT, 120, 10, 10, "Power" },
#endif
#ifdef HAVE_SELECT_POWER_KEY
    { SDLK_PAGEUP, 120, 40, 10, "Vol+" },
    { SDLK_PAGEDOWN, 120, 60, 10, "Vol-" },
#endif
    { 0, 0, 0, 0, "None" }
};
