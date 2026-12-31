/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the app remembers besides the accounts: nothing secret. */
#ifndef AUTHENTICATOR_VIEW_STATE_H
#define AUTHENTICATOR_VIEW_STATE_H

#include "plugin.h"

struct view_state {
    uint32_t magic, version;
    int32_t account;            /* the one last chosen */
    int32_t right_zone;         /* the last one chosen or kept here */
    uint8_t zone_is_chosen;
};
extern struct view_state view_state;

/* After the accounts */
void view_state_load(void);
void view_state_save(void);
/* The user says that the accounts' zone is right; saved at once */
void view_state_zone_is_right(void);
/* It may be a wrong one from otp.c, and the user hasn't said */
bool view_state_zone_is_doubtful(void);

#endif
