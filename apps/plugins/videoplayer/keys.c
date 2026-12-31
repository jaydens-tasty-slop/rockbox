/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: what the buttons mean.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "player.h"

/* Directions as the picture is held */
enum key key_of(long button)
{
    static const enum key dirs[] = { K_UP, K_RIGHT, K_DOWN, K_LEFT };
    int dir;

    switch (button & ~(BUTTON_REL | BUTTON_REPEAT))
    {
#if CONFIG_KEYPAD == TS28_PAD
    /* the touch grid's middle row and column (BUTTON_LEFT and BUTTON_RIGHT
     * are its sides), and the keys beside the screen */
    case BUTTON_TOPMIDDLE:      dir = 0; break;
    case BUTTON_BOTTOMMIDDLE:   dir = 2; break;
    case BUTTON_CENTER:
    case BUTTON_PLAY:           return K_SELECT;
    case BUTTON_MENU:           return K_MENU;
    case BUTTON_BACK:           return K_BACK;
#else
    case BUTTON_UP:     dir = 0; break;
    case BUTTON_DOWN:   dir = 2; break;
    case BUTTON_SELECT: return K_SELECT;
#endif
    case BUTTON_RIGHT:  dir = 1; break;
    case BUTTON_LEFT:   dir = 3; break;
#ifdef BUTTON_VOL_UP
    case BUTTON_VOL_UP:   return K_VOL_UP;
    case BUTTON_VOL_DOWN: return K_VOL_DOWN;
#endif
#ifdef HAVE_PAD_BUTTONS
    case BUTTON_PAD_A:  return K_SELECT;
    case BUTTON_PAD_B:  return K_BARS;
    case BUTTON_PAD_X:  return K_CAPTIONS;
    case BUTTON_PAD_Y:  return K_AUDIO;
    case BUTTON_PAD_L1: return K_PREV;
    case BUTTON_PAD_R1: return K_NEXT;
    case BUTTON_PAD_L2: return K_LEFT;      /* as the picture is held */
    case BUTTON_PAD_R2: return K_RIGHT;
    case BUTTON_PAD_MENU: return K_MENU;
    case BUTTON_PAD_VIEW: return K_INFO;
    case BUTTON_PAD_HOME: return K_QUIT;
#endif
    default:            return K_NONE;
    }
    if (video_turned())
        dir = (dir + (settings.rotation == ROTATE_CW ? 3 : 1)) % 4;
    return dirs[dir];
}

/* The button whose press closed the menu: the rest of that press (its
 * repeats, its release) was the menu's too. As a tap, Left out of the menu
 * also seeked back, and the long decode after it ate a held Select's
 * repeats: no menu but a pause */
static long menu_closer;

/* What a button does: pressed, held (EV_HOLD once, then EV_REPEAT),
 * tapped (released unheld) or released after a hold; EV_NONE: the rest of
 * a press that closed the menu */
enum key_event event_of(long button)
{
    static bool held;
    if (menu_closer)
    {
        bool rest = (button & (BUTTON_REL | BUTTON_REPEAT)) &&
                    (button & ~(BUTTON_REL | BUTTON_REPEAT)) == menu_closer;
        if (!rest || (button & BUTTON_REL))
            menu_closer = 0;
        if (rest)
            return EV_NONE;
    }
    if (button & BUTTON_REL)
    {
        bool was = held;
        held = false;
        return was ? EV_RELEASE : EV_TAP;
    }
    if (button & BUTTON_REPEAT)
    {
        if (held)
            return EV_REPEAT;
        held = true;
        return EV_HOLD;
    }
    held = false;
    return EV_PRESS;
}

void ignore_rest_of(long button)
{
    menu_closer = button & ~(BUTTON_REL | BUTTON_REPEAT);
}

/* Play or Pause from a headset (AVRCP) or a keyboard: this player's
 * play/pause, as a toggle. A headset picks Play or Pause from the status
 * we report, the music's, which is stopped while a video plays. */
bool is_play_key(long button)
{
#ifdef HAVE_BLUETOOTH
    if (button == SYS_BT_PLAY)
        return true;
#endif
#ifdef HAVE_MULTIMEDIA_KEYS
    if (button == BUTTON_MULTIMEDIA_PLAYPAUSE)
        return true;
#endif
    return false;
}

/* The core's handling of an event, but not of the play keys: the music's
 * resume would find the audio buffer taken (an OOM splash) */
long default_event(long button)
{
    if (is_play_key(button))
        return 0;
    return rb->default_event_handler(button);
}

long wait_button(void (*draw)(void))
{
    for (;;)
    {
        long next = osd_card_next_change();
        long timeout = next ? MAX(next - *rb->current_tick, 0) : HZ;
        long button = rb->button_get_w_tmo(timeout);
        if (button != BUTTON_NONE)
            return button;
        draw();
    }
}
