/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The open file, the stretch of it that shows, and the whole of it in small.
 * Both are read a little at a time while the user looks. */
#ifndef WAVEVIEW_RECORDING_H
#define WAVEVIEW_RECORDING_H

#include "plugin.h"
#include "overview.h"
#include "view.h"

struct recording {
    char path[MAX_PATH];
    const char *name;                   /* the end of path */
    uint32_t bytes;                     /* the file's size */
    enum wave_status status;
    struct wave wave;
};
extern struct recording recording;

/* false: there is nothing to show, and status says why */
bool recording_open(const char *path);
void recording_close(void);

/* Begin with all of it in so many columns */
void recording_fit(int columns);
/* Show this stretch: what is known of it at once, the rest as it is read */
void recording_show(const struct view *view, int lanes);

struct news {
    struct changes shown;               /* columns; first > last: none */
    bool whole;
};
/* Read for so many ticks. false: all is as good as it gets. */
bool recording_read(int ticks, struct news *news);

/* The furthest from silence of all that was read to be shown, 0..32768 */
int recording_loudest(void);

const struct overview *recording_shown(void);
const struct overview *recording_whole(void);

#endif
