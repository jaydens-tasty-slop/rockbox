/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "autofire.h"

#define AUTOFIRE_FILE PLUGIN_DATA_DIR "/autofire.txt"

#if defined(TOUCHSCREEN_POINTS) && TOUCHSCREEN_POINTS == 1
#define ON_BY_DEFAULT true
#else
#define ON_BY_DEFAULT false
#endif

bool autofire_get(void)
{
    char state = 0;
    int fd = rb->open(AUTOFIRE_FILE, O_RDONLY);

    if (fd >= 0) {
        rb->read(fd, &state, 1);
        rb->close(fd);
    }
    return state ? state == '1' : ON_BY_DEFAULT;
}

void autofire_set(bool is_on)
{
    int fd = rb->open(AUTOFIRE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);

    if (fd >= 0) {
        rb->fdprintf(fd, "%d\n", is_on);
        rb->close(fd);
    }
}

const char *autofire_name(bool is_on)
{
    return is_on ? "Fire by itself: on" : "Fire by itself: off";
}
