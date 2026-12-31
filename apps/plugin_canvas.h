/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The plugins' canvas (HAVE_PLUGIN_CANVAS, config.h): plugins draw in a part
 * of the panel that its round corners leave free, as if it were all there is.
 * The core's own screens keep the whole panel, a plugin's menus too. */
#ifndef PLUGIN_CANVAS_H
#define PLUGIN_CANVAS_H

#include "config.h"

#ifdef HAVE_PLUGIN_CANVAS
#include "screen_access.h"

void plugin_canvas_begin(void);
void plugin_canvas_end(void);

/* Around a screen of the core's own; they nest, and do nothing without a
 * plugin that has the canvas */
void plugin_canvas_pause(void);
void plugin_canvas_resume(void);

/* The plugin shows a list of the core's: it has the whole panel, between its
 * redraws too, until the plugin clears the screen */
void plugin_canvas_list(void);

/* For rb->lcd_clear_display(), rb->lcd_update(), rb->lcd_update_rect() and
 * their like in rb->screens[] */
void plugin_canvas_clear(void);
void plugin_canvas_update(void);
void plugin_canvas_update_rect(int x, int y, int width, int height);
void plugin_canvas_update_viewport(void);
void plugin_canvas_update_viewport_rect(int x, int y, int width, int height);

#else
static inline void plugin_canvas_pause(void) { }
static inline void plugin_canvas_resume(void) { }
#endif /* HAVE_PLUGIN_CANVAS */

#endif /* PLUGIN_CANVAS_H */
