/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Periodic Table's screens, a file for each. */
#ifndef PERIODIC_TABLE_APP_H
#define PERIODIC_TABLE_APP_H

#include "colors.h"
#include "elements.h"
#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/periodic_table.h"

extern int current_element;             /* looked at last */

extern const struct ui_screen table_screen, colors_screen;
void open_card(int number);
void open_find(void);
void table_menu(void);

#endif
