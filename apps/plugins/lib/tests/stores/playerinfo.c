/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"
#include "../../../playerinfo/saved.h"

const char *const store_name = "My Player";
const bool store_is_settings = false;

void store_load(void)
{
    saved_load();
}

int store_number(void) { return saved.tidied_files; }

void store_set(int number)
{
    saved.has_tidied = true;
    saved.tidied_files = number;
}

bool store_save(void)
{
    saved_store();
    return false;                       /* it doesn't say */
}
