/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The spectrum over time: time across, low notes at the bottom, and colour
 * for how loud. */
#include "spectrum.h"
#include "level.h"
#include "palette.h"
#include "plot.h"
#include "view_memory.h"
#include "views.h"

enum style { STYLE_SCROLL, STYLE_SWEEP };

/* The history is kept in shades, not pixels, and stretched over the plot. A
 * column of it is one or two pixels wide. */
#define COLUMN_WIDTH    (LCD_WIDTH > 160 ? 2 : 1)
#define SHADES          15              /* the brightest */
#define BLENDS          8               /* steps from one band to the next */

static uint8_t (*const history)[HISTORY_BANDS / 2] =
    view_memory.spectrogram;
static int newest;                      /* the column written last */
static int column_ticks;                /* since then */

/* The screen's colours for what is between two shades too */
static fb_data colors[SHADES * BLENDS + 1];

static enum style style(void)
{
    return view_style(VIEW_SPECTROGRAM);
}

/* ---- the layout ---- */

struct layout { struct rect gutter, plot; };

static struct layout layout_in(struct rect area)
{
    struct layout layout;

    rect_cut_top(&area, ui_metrics.text + (UI_SMALL ? 1 : 4));
    layout.gutter = rect_cut_left(&area, plot_gutter());
    layout.plot = area;
    layout.plot.w = MIN(area.w / COLUMN_WIDTH, HISTORY_COLUMNS) * COLUMN_WIDTH;
    return layout;
}

static int column_count(struct rect plot)
{
    return plot.w / COLUMN_WIDTH;
}

/* ---- updating ---- */

static int ticks_a_column(void)
{
    static const uint8_t ticks[] = { 12, 6, 3 };

    return ticks[options.values[OPTION_SPEED]];
}

/* The sweep's newest column and the cursor in front of it */
static struct rect sweep_part(struct rect plot)
{
    return (struct rect){ plot.x + newest * COLUMN_WIDTH, plot.y,
                          2 * COLUMN_WIDTH, plot.h };
}

/* Always in decibels: on a linear scale all but the loudest would be blank */
static int shade_of(int level)
{
    return (level_decibel_position(level) * SHADES + FULL_POSITION / 2) /
           FULL_POSITION;
}

static void write_column(struct rect plot, const int16_t *levels)
{
    newest = (newest + 1) % column_count(plot);
    for (int i = 0; i < HISTORY_BANDS; i += 2)
        history[newest][i / 2] = shade_of(levels[i]) |
                                 shade_of(levels[i + 1]) << 4;
    show_changed(style() == STYLE_SWEEP ? sweep_part(plot) : plot);
}

static void spectrogram_update(struct rect area, int elapsed)
{
    static int16_t levels[HISTORY_BANDS];
    struct rect plot = layout_in(area).plot;

    column_ticks += elapsed;
    if (column_ticks < ticks_a_column())
        return;
    spectrum_update();
    spectrum_bands(levels, HISTORY_BANDS);
    /* a late frame gets as many columns as it missed, so that the time across
     * stays true */
    for (; column_ticks >= ticks_a_column(); column_ticks -= ticks_a_column())
        write_column(plot, levels);
}

/* ---- drawing ---- */

/* The column of the history that is at a pixel of the plot */
static int column_at(struct rect plot, int x)
{
    int column = x / COLUMN_WIDTH;

    if (style() == STYLE_SCROLL)
        column += newest + 1;
    return column % column_count(plot);
}

static int shade_at(const uint8_t *column, int band)
{
    return column[band / 2] >> (band % 2 * 4) & 0xf;
}

/* A row of the plot: between two bands, and the share of the upper one */
static void draw_row(struct rect plot, int y)
{
    fb_data *row = workspace.pixels;
    int place = (rect_bottom(plot) - 1 - y) * (HISTORY_BANDS - 1) * BLENDS /
                plot.h;
    int band = place / BLENDS, share = place % BLENDS;

    for (int x = 0; x < plot.w; x += COLUMN_WIDTH) {
        const uint8_t *column = history[column_at(plot, x)];
        fb_data color = colors[shade_at(column, band) * (BLENDS - share) +
                               shade_at(column, band + 1) * share];
        row[x] = color;
        row[x + COLUMN_WIDTH - 1] = color;
    }
    ui_image((struct rect){ plot.x, y, plot.w, 1 }, row, plot.w);
}

static void draw_history(struct rect plot)
{
    for (int y = plot.y; y < rect_bottom(plot); y++)
        if (ui_visible((struct rect){ plot.x, y, plot.w, 1 }))
            draw_row(plot, y);
    if (style() == STYLE_SWEEP) {
        struct rect cursor = sweep_part(plot);
        cursor.x += COLUMN_WIDTH;
        cursor.w = COLUMN_WIDTH;
        ui_fill(rect_intersection(cursor, plot), ui_colors.text);
    }
}

static void spectrogram_draw(struct rect area)
{
    struct layout layout = layout_in(area);
    char text[16];

    if (ui_visible(layout.gutter))
        plot_frequencies_up(layout.plot, layout.gutter);
    rb->snprintf(text, sizeof(text), "%d s",
                 column_count(layout.plot) * ticks_a_column() / HZ);
    plot_readout(area, text);
    draw_history(layout.plot);
}

static void spectrogram_enter(struct rect area)
{
    (void)area;
    memset(&view_memory, 0, sizeof(view_memory));
    newest = column_ticks = 0;
    for (int i = 0; i < (int)ARRAYLEN(colors); i++) {
        ui_color color = palette_heat(i * FULL_POSITION /
                                      (SHADES * BLENDS));
        colors[i] = LCD_RGBPACK(color >> 16, (color >> 8) & 0xff,
                                color & 0xff);
    }
}

static const ui_text_id styles[] = { VISUALIZER_SCROLL, VISUALIZER_SWEEP };

const struct view spectrogram_view = {
    .name = "Spectrogram", .title = VISUALIZER_SPECTROGRAM,
    .styles = styles, .style_count = ARRAYLEN(styles),
    .enter = spectrogram_enter, .update = spectrogram_update,
    .draw = spectrogram_draw,
};
