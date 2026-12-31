/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"
#include "../../tilt/saved.h"

const char *const store_name = "the tilt games";
const bool store_is_settings = false;
static int best[20], settings[2];

/* After the settings, which are another file */
void store_load(void)
{
    saved_read("tilt.dat", 1, settings, sizeof(settings));
    saved_read("tray.dat", 1, best, sizeof(best));
}

int store_number(void) { return best[3]; }
void store_set(int number) { best[3] = number; }
bool store_save(void) { return saved_write("tray.dat", 1, best, sizeof(best)); }
