/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What Say Again keeps between runs. Nothing that was heard is in it. */
#ifndef SAY_AGAIN_SAVED_H
#define SAY_AGAIN_SAVED_H

#include "plugin.h"

struct saved {
    uint32_t version;
    uint8_t voice;              /* enum voice */
    uint8_t listens;            /* when it was left; else it was quiet */
    uint8_t may_listen;         /* the user has been asked and said yes */
    uint8_t sensitivity;        /* enum sensitivity */
};
extern struct saved saved;

void saved_load(void);
void saved_store(void);         /* if something changed */

#endif
