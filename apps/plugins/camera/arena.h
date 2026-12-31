/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A driver may need the memory of ordinary plugins, the arena, for its
 * preview (the SL6806's does). So what uses the camera is an overlay, in the
 * audio memory, and a small plugin starts it (lib/overlay.h). The overlay
 *
 *     arena_save()            what the arena holds of the small plugin
 *     camera_open() ...
 *     camera_close()          on every way out, also for USB and power-off
 *     arena_restore()
 *
 * and returns. While the camera is open the arena can't even be read, so
 * nothing of the small plugin may be registered with the core
 * (ui_step_aside()).
 *
 * The codecs' memory next to it is the camera's too, but needn't be saved:
 * who takes the audio memory, as an overlay does, ends playback and with it
 * the codec, and without that memory no other starts. */
#ifndef CAMERA_ARENA_H
#define CAMERA_ARENA_H

#include "plugin.h"

/* How much there is to save, if the plugin uses it up to `end`. After its
 * own image that is what it has of rb->plugin_get_buffer(). */
size_t arena_used(const void *end);
/* Copies arena_used() bytes to `copy`, aligned to 4 */
void arena_save(const void *end, void *copy);
/* Puts them back, once, and clears the copy, which may hold secrets. */
void arena_restore(void);

/* The audio memory below the overlay itself. *size: 0 if there is none. */
void *arena_work_memory(size_t *size);

#endif
