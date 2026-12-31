/* SPDX-License-Identifier: GPL-2.0-or-later */
/* As all the apps that keep settings only: ui_saved_load_settings() */
#include "store.h"
#include "../../../tuner/saved.h"

const char *const store_name = "Tuner";
const bool store_is_settings = true;

void store_load(void) { saved_load(); }
int store_number(void) { return saved.reference - 440; }
void store_set(int number) { saved.reference = 440 + number; }

bool store_save(void)
{
    saved_store();
    return false;
}
