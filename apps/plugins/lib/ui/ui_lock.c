/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Power's tap locks the player with the screen out. The core takes the keys
 * and touches then; the app goes on, unless its screen says that it pauses. */
#include "ui_internal.h"

#ifdef HAVE_KEYLOCK_SCREEN_OFF

static bool was_locked;
static const struct ui_screen *paused_screen;
static long paused_at;

void ui_lock_init(void)
{
    was_locked = false;
    paused_screen = NULL;
    rb->plugin_keeps_running_locked(true);
}

static void lock(void)
{
    const struct ui_screen *screen = ui_current();

    /* what is held now is let go unseen */
    ui_input_after_core_screen();
    ui_forget_presses();
    if (screen->pauses_locked && screen->pauses_locked()) {
        paused_screen = screen;
        paused_at = *rb->current_tick;
    }
}

static void unlock(void)
{
    const struct ui_screen *screen = paused_screen;

    if (!screen)
        return;
    paused_screen = NULL;
    ui_ticks_from_now();
    if (screen->resumed)
        screen->resumed(*rb->current_tick - paused_at);
    ui_redraw();
}

bool ui_lock_look(void)
{
    bool is_locked = rb->plugin_is_locked();

    if (is_locked == was_locked)
        return false;
    was_locked = is_locked;
    if (is_locked)
        lock();
    else
        unlock();
    return true;
}

bool ui_is_paused(void)
{
    return paused_screen && paused_screen == ui_current();
}

bool ui_always(void)
{
    return true;
}

#endif
