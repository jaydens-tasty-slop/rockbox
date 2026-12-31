/* Touch players: a game that uses directions has the on-screen pad below its
 * picture; for the others the whole panel is the one button they have, with a
 * menu button in the corner. */
#ifndef CGL_TOUCH_H
#define CGL_TOUCH_H

#include "plugin.h"

#ifdef HAVE_ONSCREEN_PAD

enum cgl_touch_result {
    CGL_TOUCH_PLAY,
    CGL_TOUCH_MENU,
    CGL_TOUCH_LEAVE,
    CGL_TOUCH_USB,
};

/* Once, before the first menu; false: no room for the pad. */
bool cgl_touch_begin(bool uses_directions);
/* Before the plugin ends, a menu open or not */
void cgl_touch_end(void);

/* The rows the picture can have: from *top, returns how many */
int cgl_touch_rows(int *top);

/* Around the time a game runs; menus have the panel outside of it. */
void cgl_touch_play_begin(void);
void cgl_touch_play_end(void);

/* The game's buttons for its next frame */
enum cgl_touch_result cgl_touch_read(void);

#endif
#endif
