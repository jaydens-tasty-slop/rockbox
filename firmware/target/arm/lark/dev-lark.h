/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef DEV_LARK_H
#define DEV_LARK_H

/* LARK_DEV builds (the shared part is devlog.h): the run config and log ring
 * in RAM that a reset into download mode keeps (dev-lark.c). */
void lark_dev_init(void);
/* From the tick: the crumb, the battery line, and the return to download
 * mode once the run time is up */
void lark_dev_tick(void);

#endif /* DEV_LARK_H */
