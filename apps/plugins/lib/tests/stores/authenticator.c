/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "store.h"
#include "../../../authenticator/accounts.h"
#include "../../../authenticator/view_state.h"
#include "../../../authenticator/zones.h"

const char *const store_name = "Authenticator's view";
const bool store_is_settings = false;

/* of its other files */
struct accounts accounts;
int zone_meant_by_old(int zone) { return zone; }

void store_load(void) { view_state_load(); }
int store_number(void) { return view_state.account; }
void store_set(int number) { view_state.account = number; }

bool store_save(void)
{
    view_state_save();
    return false;                       /* it doesn't say */
}
