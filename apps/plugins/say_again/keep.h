/* SPDX-License-Identifier: GPL-2.0-or-later */
/* "Keep this one": writes what it said to a WAV file in the folder for
 * recordings. In pieces, so that the picture goes on moving. */
#ifndef SAY_AGAIN_KEEP_H
#define SAY_AGAIN_KEEP_H

#include "voices.h"

/* false: no file could be made */
bool keep_start(const struct recording *recording, enum voice voice);
enum keeping { KEEP_GOES_ON, KEEP_DONE, KEEP_FAILED };
enum keeping keep_more(void);
/* The file's name without its folder */
const char *keep_name(void);

#endif
