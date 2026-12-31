/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PMU_SETUP_YP4_H
#define PMU_SETUP_YP4_H

#include <stdbool.h>
#include "sl6801.h"

/* The PMU interface's words (Y4-F-0021 step 3) and the core regulator's bits
 * (Y4-F-0021 step 9, Y4-F-0100), for the set-up and the power-off. Not from
 * a datasheet (there is none): named by address or bit where the role is
 * not known. */
#define PMU_IF_CTRL       (PMU_BASE + 0x100)    /* bit 31: start / busy;
                                                 * bit 0: on */
#define PMU_IF_CFG        (PMU_BASE + 0x120)
#define REGULATOR         PMU_PORT_CORE_LDO
#define REGULATOR_BUSY    (1u << 31)
#define REGULATOR_B29     (1u << 29)
#define REGULATOR_B25     (1u << 25)
#define REGULATOR_B19     (1u << 19)
#define REGULATOR_B16     (1u << 16)
#define REGULATOR_B13     (1u << 13)
#define PORT_A4_BIT4      (1u << 4)             /* of PMU_PORT_A4 */

/* Stock's start-up PMU set-up (pmu-setup-yp4.c); once, before any driver */
void yp4_pmu_setup(void);
/* Output 6, the tuner's supply (Y4-F-0229): 3100 mV and on, or off. Thread
 * context; false: the PMU did not take it */
bool yp4_pmu_output6(bool on);

#endif
