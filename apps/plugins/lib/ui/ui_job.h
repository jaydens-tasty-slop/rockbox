/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Work that takes a while: done in slices of time on a screen that shows how
 * far it is and has a Stop button. The music plays on and keys and touch
 * answer meanwhile. */
#ifndef PLUGIN_UI_JOB_H
#define PLUGIN_UI_JOB_H

#include "plugin.h"

struct ui_job_status {
    int permille;               /* done; -1: there is no telling */
    unsigned count;             /* in large numerals */
    const char *unit;           /* what it counts: "files" */
    const char *place;          /* where it is now, or NULL */
};

struct ui_job {
    const char *title;
    /* A few milliseconds of it; false: finished */
    bool (*step)(void);
    void (*status)(struct ui_job_status *status);
    /* Always called once: finished, stopped, or the app is leaving */
    void (*finish)(bool complete);
};

/* Show the job's screen. It goes back by itself to the screen before. */
void ui_job_run(const struct ui_job *job);
/* The app is leaving */
void ui_job_abandon(void);

#endif
