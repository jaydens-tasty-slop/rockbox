/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which SL6806 player this is, by the installer's flag, and what a build for
 * another one does (model-yp4.c) */
#ifndef MODEL_YP4_H
#define MODEL_YP4_H

#include "config.h"
#include <stdbool.h>
#include "board-flag-yp3.h"

/* Once, first in system_init(): before the PMU, the pads or any driver */
void sl6806_model_read(void);
/* What the flash holds; its ignored field is NULL for a flag in use */
const struct board_flag *sl6806_model_flag(void);
/* The table's FIRM length */
uint32_t sl6806_table_len(void);
/* The flag in use names another player: only USB starts. That ends in a
 * power-off, so release builds wait for one that is proven: until then they
 * start as without the flag. */
#if defined(YP3_DEV) || defined(YP4_REAL_POWEROFF)
#define SL6806_REFUSE_OTHER_MODEL
bool sl6806_other_model(void);
#else
static inline bool sl6806_other_model(void)
{
    return false;
}
#endif
/* power_init(), then: USB without a disk, off without a host */
void sl6806_other_model_run(void) __attribute__((noreturn));

#endif
