/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef DEV_FM_YP3_H
#define DEV_FM_YP3_H

#include <stdbool.h>

/* Dev shell commands of the SL6801 and SL6806 players with a tuner */
bool yp3_dev_fm(char *arg);         /* fm KHZ|off */
bool yp3_dev_fmregs(char *arg);
bool yp3_dev_fmgain(char *arg);     /* fmgain N */
bool yp3_dev_micgain(char *arg);    /* micgain N */
bool yp3_dev_fmmon(char *arg);

#endif
