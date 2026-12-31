/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What touch_edges.c and the core's gesture.c use of plugin.h and the core */
#ifndef TEST_TOUCH_PLUGIN_H
#define TEST_TOUCH_PLUGIN_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#define HZ 100
#define LCD_WIDTH 240
#define LCD_HEIGHT 320
#define HAVE_TOUCHSCREEN
#define HAVE_TOUCH_FLING
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define TIME_AFTER(a, b) ((long)(b) - (long)(a) < 0)

#define BUTTON_REL 0x02000000
#define BUTTON_REPEAT 0x04000000
#define BUTTON_TOUCHSCREEN 0x08000000

enum { TOUCHEVENT_NONE, TOUCHEVENT_PRESS, TOUCHEVENT_CONTACT,
       TOUCHEVENT_RELEASE };
struct touchevent { int type; short x, y; long tick; };

struct viewport { int x, y, width, height; };
static inline bool viewport_point_within_vp(const struct viewport *vp,
                                            int x, int y)
{
    return x >= vp->x && y >= vp->y;
}
static inline int touchscreen_get_scroll_threshold(void) { return 8; }

struct gesture;             /* gesture.h may have included this file */
struct gesture_event;
struct gesture_vel;
#include "../../../../gesture.h"

struct plugin_api {
    volatile long *current_tick;
    intptr_t (*button_get_data)(void);
    int (*button_queue_count)(void);
    void (*gesture_reset)(struct gesture *g);
    void (*gesture_process)(struct gesture *g, const struct touchevent *ev);
    bool (*gesture_get_event_in_vp)(struct gesture *g,
                                    struct gesture_event *gevt,
                                    const struct viewport *vp);
    void (*gesture_vel_reset)(struct gesture_vel *gv);
    void (*gesture_vel_process)(struct gesture_vel *gv,
                                const struct touchevent *ev);
};
extern const struct plugin_api *rb;

#endif
