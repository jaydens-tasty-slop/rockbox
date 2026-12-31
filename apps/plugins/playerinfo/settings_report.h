/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The settings that are not as Rockbox comes: often what a problem is. */
#ifndef PLAYERINFO_SETTINGS_REPORT_H
#define PLAYERINFO_SETTINGS_REPORT_H

#include "plugin.h"

int settings_changed_count(void);
/* "name: value" lines, as in a .cfg file */
void settings_report_write(int fd);

#endif
