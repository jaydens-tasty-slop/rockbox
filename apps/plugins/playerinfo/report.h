/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Everything the app knows, in a text file to send with a question. */
#ifndef PLAYERINFO_REPORT_H
#define PLAYERINFO_REPORT_H

#include "plugin.h"

#define REPORT_FILE "/my_player.txt"

bool report_save(void);

#endif
