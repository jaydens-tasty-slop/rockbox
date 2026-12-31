/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Touch for a demo or a tool that reads its own keys and shows no controls:
 * include this in its main file, below the other headers, and nothing else.
 * Swiping up from the bottom edge (Home) or right from the left edge (Back)
 * leaves; a line at the start says so. A tap is the button of the touch grid
 * that it is on, or the direction or Select of pluginlib_actions. */
#ifndef PLUGIN_LIB_SWIPE_LEAVE_H
#define PLUGIN_LIB_SWIPE_LEAVE_H

#include "plugin.h"

#if defined(HAVE_TOUCH_GESTURES) && defined(HAVE_MODERN_PLUGINS)
#define USE_SWIPE_LEAVE

enum plugin_status swipe_leave_run(enum plugin_status (*demo)(const void *),
                                  const void *parameter);

#ifndef SWIPE_LEAVE_LIB                 /* swipe_leave.c itself */
static enum plugin_status demo_start(const void *parameter);

enum plugin_status plugin_start(const void *parameter)
{
    return swipe_leave_run(demo_start, parameter);
}
#define plugin_start demo_start
#endif

#endif
#endif
