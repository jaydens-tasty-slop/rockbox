/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The recording as a picture */
#ifndef WAVEVIEW_PLOT_H
#define WAVEVIEW_PLOT_H

#include "lib/ui/ui.h"
#include "overview.h"
#include "view.h"

/* Each lane's wave, one column of pixels for a column: the peaks in a pale
 * tone, the average in a strong one */
void plot_waves(struct rect r, const struct overview *overview);
/* Times above the columns, with their marks at the bottom of r */
void plot_times(struct rect r, const struct view *view,
                const struct wave *wave);

#endif
