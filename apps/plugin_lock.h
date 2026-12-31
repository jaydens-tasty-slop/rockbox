/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 the Rockbox contributors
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
/* Power's tap while a plugin runs: it locks the keys and the touchscreen with
 * the screen out, as in the core's own screens (action.c). A plugin stands
 * still inside the read of its buttons until the next tap; one that keeps
 * running reads that nothing is pressed. Power held is the plugin's: the
 * press comes with its first repeat. USB and power-off always come through. */
#ifndef PLUGIN_LOCK_H
#define PLUGIN_LOCK_H

#include <stdbool.h>

#ifdef HAVE_KEYLOCK_SCREEN_OFF
void plugin_lock_begin(const char *plugin);
void plugin_lock_end(void);

/* button_get_w_tmo(), button_status() and button_clear_queue() for plugins */
long plugin_lock_button_get(int ticks);
int plugin_lock_status(int buttons);
void plugin_lock_clear_queue(void);

/* The plugin API's */
void plugin_keeps_running_locked(bool on);
bool plugin_is_locked(void);
long plugin_locked_ticks(void); /* how long it stood still, since its start */
#endif

#endif /* PLUGIN_LOCK_H */
