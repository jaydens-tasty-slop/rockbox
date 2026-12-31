/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The views. Each keeps its own state, brings it up to date from the newest
 * samples, says what changed, and draws. */
#ifndef VISUALIZER_VIEWS_H
#define VISUALIZER_VIEWS_H

#include "lib/ui/ui.h"
#include "options.h"
#include "plugintexts/visualizer.h"

struct view {
    const char *name;           /* for the log */
    ui_text_id title;
    const ui_text_id *styles;   /* NULL if there is only one */
    int style_count;
    /* It is about to show, or its style or a setting changed */
    void (*enter)(struct rect area);
    /* `elapsed` ticks have passed. Calls show_changed() for what moved. */
    void (*update)(struct rect area, int elapsed);
    void (*draw)(struct rect area);
};

extern const struct view meters_view, scope_view, spectrum_view,
                         spectrogram_view, tide_view, bloom_view;
extern const struct view *const views[VIEW_COUNT];

/* The style chosen for a view */
static inline int view_style(enum view_id view)
{
    return options.styles[view];
}

/* Draw r again for the next frame, as far as it can be seen (show.c) */
void show_changed(struct rect r);

#endif
