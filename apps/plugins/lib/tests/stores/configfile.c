/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"
#include "../../configfile.h"

const char *const store_name = "configfile.c";
const bool store_is_settings = true;
static int number;
static const struct configdata entries[] = {
    { TYPE_INT, 0, 9, { .int_p = &number }, "number", NULL },
};

void store_load(void)
{
    number = 0;
    configfile_load("test.cfg", entries, ARRAYLEN(entries), 0);
}

int store_number(void) { return number; }
void store_set(int wanted) { number = wanted; }

bool store_save(void)
{
    return configfile_save("test.cfg", entries, ARRAYLEN(entries), 0) == 0;
}
