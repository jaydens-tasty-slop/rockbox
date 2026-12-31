/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef WAVEVIEW_SAVED_H
#define WAVEVIEW_SAVED_H

#include "plugin.h"

struct saved {
    uint32_t version;
    uint32_t mixed;                     /* one wave for all channels */
};
extern struct saved saved;

void saved_load(void);
void saved_save(void);

#endif
