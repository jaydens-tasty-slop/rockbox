/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What to tidy up: of these names the number says which are wanted */
#include "store.h"
#include "../../../playerinfo/junk_list.h"

const char *const store_name = "Tidy up";
const bool store_is_settings = false;

void store_load(void)
{
    static const char list[] = "a: no\nb: no\nc: no\nd: no\n"
                               "e: no\nf: no\ng: no\nh: no\n";
    int file = open(PLUGIN_APPS_DATA_DIR "/disktidy.config",
                    O_WRONLY | O_CREAT);

    write(file, list, sizeof(list) - 1);
    close(file);
    junk_list_load();
}

int store_number(void) { return junk_list_count(true); }

void store_set(int number)
{
    for (int i = 0; i < junk_type_count; i++)
        if (junk_list_is_wanted(i) != (i < number))
            junk_list_toggle(i);
}

bool store_save(void)
{
    junk_list_save();
    return false;
}
