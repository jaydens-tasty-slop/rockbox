/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Long work on a screen that shows how far it is, done from its tick(). (For
 * a screen that shows nothing else there is lib/ui/ui_job.h.) */
#ifndef FILETOOLS_WORK_H
#define FILETOOLS_WORK_H

#include "plugin.h"

/* The tick rate while it runs: enough is left for the music and the keys */
#define WORK_TICKS_A_SECOND 20

/* Do steps for a few milliseconds. false: the last one said it's finished */
bool work_do_some(bool (*step)(void));
/* Is it time to draw the progress again? A few times a second. */
bool work_shows_now(void);

#endif
