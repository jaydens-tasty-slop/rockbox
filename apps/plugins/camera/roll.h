/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The pictures and videos on the card: their names, and a list of them.
 *
 *     /DCIM/Camera/CAM_0012_20261222_231500.jpg
 *
 * The number is one higher than any there is, so nothing is overwritten and
 * the order is right on a player that doesn't know the time. The date and
 * time are left out then. */
#ifndef CAMERA_ROLL_H
#define CAMERA_ROLL_H

#include "plugin.h"

struct shot {
    uint32_t number;                    /* 0: none */
    uint32_t date, time;                /* 20261222 and 231500; 0: unknown */
    bool is_video;
};

/* Look at what is on the card */
void roll_init(void);
/* The newest, or one with number 0 */
struct shot roll_newest(void);

/* A name for a new one, and the folder if it isn't there. false: neither
 * can be made. The path has room for MAX_PATH. */
bool roll_new_shot(struct shot *shot, bool is_video, char *path);
/* It has been written: it is the newest */
void roll_add(const struct shot *shot);

void roll_path(const struct shot *shot, char *path);
bool roll_delete(const struct shot *shot);

/* The newest `most` of them, the newest first; returns how many */
int roll_list(struct shot *shots, int most);

/* The time now; NULL: the clock isn't set */
const struct tm *roll_time_now(void);

#endif
