/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The spectrum of this moment, as bars or as a line. */
#include "spectrum.h"
#include "level.h"
#include "palette.h"
#include "plot.h"
#include "view_memory.h"
#include "views.h"

enum style { STYLE_BARS, STYLE_LINE };

#define MAX_BANDS       (LCD_WIDTH / 2)
#define LINE_STEP       2               /* pixels between the line's points */
#define SHADES          (UI_SMALL ? 4 : 8)  /* px of a bar in one colour */
#define PARTS           4               /* redrawn on their own */

static struct falling_level *const bands = view_memory.spectrum;
static struct tone tone;                /* the strongest */
static int tone_age;                    /* ticks it has been shown */
static char tone_text[24];

static enum style style(void)
{
    return view_style(VIEW_SPECTRUM);
}

/* ---- the layout ---- */

struct layout { struct rect gutter, plot, labels; };

static struct layout layout_in(struct rect area)
{
    struct layout layout;

    rect_cut_top(&area, ui_metrics.text + (UI_SMALL ? 1 : 4));
    layout.labels = rect_cut_bottom(&area, ui_metrics.text);
    layout.gutter = rect_cut_left(&area, plot_gutter());
    layout.plot = area;
    return layout;
}

/* Pixels from one band to the next */
static int band_step(void)
{
    if (style() == STYLE_LINE)
        return LINE_STEP;
    return UI_SMALL ? 5 : 7;
}

static int band_count(struct rect plot)
{
    int count = plot.w / band_step();

    return MIN(count, MAX_BANDS);
}

/* The bands fill the plot in steps of whole pixels */
static struct rect used_part(struct rect plot)
{
    plot.w = band_count(plot) * band_step();
    return plot;
}

/* ---- updating ---- */

/* The rows between which a band's drawing is */
static struct rect band_rows(struct rect plot, const struct falling_level *band)
{
    return plot_rows(plot, plot_height(plot, level_position(band->peak)),
                     UI_SUBPIXELS(rect_bottom(plot)));
}

/* The rows that change when a band does: its old top, its new top and what
 * is between them; and the same for its peak */
static struct rect band_change(struct rect plot,
                               const struct falling_level *old,
                               const struct falling_level *new)
{
    int lowest = MIN(level_position(old->level), level_position(new->level));

    if (old->level == new->level && old->peak == new->peak)
        return (struct rect){ 0 };
    struct rect rows = rect_union(band_rows(plot, old), band_rows(plot, new));
    rows.h = plot_height(plot, lowest) / 16 + 3 - rows.y;
    return rows;
}

static void update_part(struct rect plot, int part, const int16_t *levels,
                        int elapsed)
{
    int count = band_count(plot);
    int first = count * part / PARTS, end = count * (part + 1) / PARTS;
    struct rect changed = { 0 };

    for (int i = first; i < end; i++) {
        struct falling_level old = bands[i];
        falling_level_update(&bands[i], levels[i], elapsed);
        plot_join(&changed, band_change(plot, &old, &bands[i]));
    }
    if (rect_is_empty(changed))
        return;
    /* the line between two parts belongs to both */
    changed.x = plot.x + MAX(first - 1, 0) * band_step();
    changed.w = (end - MAX(first - 1, 0)) * band_step();
    show_changed(changed);
}

/* A number that changes with every frame can't be read */
static void update_tone(struct rect area, int elapsed)
{
    tone_age += elapsed;
    if (tone_age < HZ / 4)
        return;
    tone_age = 0;
    tone = spectrum_strongest();
    if (tone.level > -900)
        rb->snprintf(tone_text, sizeof(tone_text), "%d Hz, %d dB",
                     tone.hertz, tone.level / 10);
    else
        tone_text[0] = '\0';
    show_changed(plot_readout_rect(area));
}

static void spectrum_view_update(struct rect area, int elapsed)
{
    static int16_t levels[MAX_BANDS];
    struct rect plot = layout_in(area).plot;

    spectrum_update();
    spectrum_bands(levels, band_count(plot));
    for (int i = 0; i < PARTS; i++)
        update_part(plot, i, levels, elapsed);
    update_tone(area, elapsed);
}

/* ---- bars ---- */

static void draw_band_bar(struct rect plot, int index)
{
    const struct falling_level *band = &bands[index];
    int x = plot.x + index * band_step(), width = band_step() - 2;
    int top = plot_height(plot, level_position(band->level));
    int peak = plot_height(plot, level_position(band->peak));

    if (!ui_visible((struct rect){ x, plot.y, width, plot.h }))
        return;
    for (int y = rect_bottom(plot) - SHADES;
         UI_SUBPIXELS(y + SHADES) > top; y -= SHADES) {
        int position = (rect_bottom(plot) - y) * FULL_POSITION / plot.h;
        plot_bar(x, width, MAX(UI_SUBPIXELS(y), top),
                 UI_SUBPIXELS(y + SHADES),
                 palette_bar(MIN(position, FULL_POSITION)));
    }
    if (level_position(band->peak) > 0)
        plot_bar(x, width, peak, peak + UI_SUBPIXELS(UI_SMALL ? 1 : 2),
                 ui_colors.text_dim);
}

/* ---- the line ---- */

/* A value at a pixel between two bands' */
static int between_bands(int x, int this_band, int next_band)
{
    return this_band + (next_band - this_band) * (x % LINE_STEP) / LINE_STEP;
}

/* The heights of the line and of the peaks' line at a pixel */
struct heights { int level, peak; };

static struct heights heights_at(struct rect plot, int x)
{
    const struct falling_level *band = &bands[x / LINE_STEP];
    const struct falling_level *next =
        x / LINE_STEP + 1 < band_count(plot) ? band + 1 : band;

    return (struct heights){
        plot_height(plot, level_position(between_bands(x, band->level,
                                                       next->level))),
        plot_height(plot, level_position(between_bands(x, band->peak,
                                                       next->peak))),
    };
}

/* From one column's height to the next one's, so that the line has no gaps */
static void draw_line_piece(int x, int from, int to, int thickness,
                            ui_color color)
{
    plot_bar(x, 1, MIN(from, to), MAX(from, to) + UI_SUBPIXELS(thickness),
             color);
}

static void draw_line(struct rect plot)
{
    ui_color under = ui_mix(ui_colors.background, palette_first(), 30);
    ui_color peaks = ui_mix(ui_colors.background, ui_colors.text_dim, 60);
    struct heights last = heights_at(plot, 0);
    int width = used_part(plot).w;

    for (int x = 0; x < width; x++) {
        struct heights heights = heights_at(plot, x);
        if (ui_visible((struct rect){ plot.x + x, plot.y, 1, plot.h })) {
            plot_bar(plot.x + x, 1, heights.level,
                     UI_SUBPIXELS(rect_bottom(plot)), under);
            draw_line_piece(plot.x + x, last.peak, heights.peak, 1, peaks);
            draw_line_piece(plot.x + x, last.level, heights.level, 2,
                            palette_first());
        }
        last = heights;
    }
}

/* ---- the view ---- */

static void spectrum_enter(struct rect area)
{
    (void)area;
    for (int i = 0; i < MAX_BANDS; i++)
        falling_level_reset(&bands[i]);
    tone_text[0] = '\0';
    tone_age = 0;
}

static void spectrum_draw(struct rect area)
{
    struct layout layout = layout_in(area);
    struct rect plot = used_part(layout.plot);

    plot_scale(plot, layout.gutter);
    plot_frequencies_across(plot, layout.labels);
    plot_readout(area, tone_text);

    struct rect previous = ui_clip(plot);
    if (style() == STYLE_LINE)
        draw_line(plot);
    else
        for (int i = 0; i < band_count(plot); i++)
            draw_band_bar(plot, i);
    ui_clip_restore(previous);
}

static const ui_text_id styles[] = { VISUALIZER_BARS, VISUALIZER_LINE };

const struct view spectrum_view = {
    .name = "Spectrum", .title = VISUALIZER_SPECTRUM,
    .styles = styles, .style_count = ARRAYLEN(styles),
    .enter = spectrum_enter, .update = spectrum_view_update,
    .draw = spectrum_draw,
};
