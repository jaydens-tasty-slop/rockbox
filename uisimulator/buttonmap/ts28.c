/* SPDX-License-Identifier: GPL-2.0-or-later */
/* TS28 simulator: the PC keys for the player's six keys; the mouse is the
 * touchscreen. No skin image: the window is the panel alone. */
#include <SDL.h>
#include "button.h"
#include "buttonmap.h"

int key_to_button(int keyboard_button)
{
    switch (keyboard_button)
    {
        case SDLK_UP:
        case SDLK_EQUALS:
        case SDLK_KP_PLUS:
            return BUTTON_VOL_UP;
        case SDLK_DOWN:
        case SDLK_MINUS:
        case SDLK_KP_MINUS:
            return BUTTON_VOL_DOWN;
        case SDLK_RETURN:
        case SDLK_SPACE:
            return BUTTON_PLAY;
        case SDLK_BACKSPACE:
        case SDLK_ESCAPE:
        case SDLK_LEFT:
            return BUTTON_BACK;
        case SDLK_m:
        case SDLK_RIGHT:
            return BUTTON_MENU;
        case SDLK_p:
        case SDLK_END:
            return BUTTON_POWER;
#ifdef HAVE_PAD_BUTTONS
        /* a game controller's */
        case SDLK_F6:
            return BUTTON_PAD_UP;
        case SDLK_F7:
            return BUTTON_PAD_DOWN;
        case SDLK_F8:
            return BUTTON_PAD_LEFT;
        case SDLK_F9:
            return BUTTON_PAD_RIGHT;
        case SDLK_F10:
            return BUTTON_PAD_A;
#endif
        default:
            return BUTTON_NONE;
    }
}

/* No skin: nothing to click besides the panel */
struct button_map bm[] = {
    { 0, 0, 0, 0, "None" }
};
