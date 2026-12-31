/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An oscilloscope: the wave against time, the left channel against the right,
 * and how loud the last seconds were. */
#include "level.h"
#include "palette.h"
#include "plot.h"
#include "samples.h"
#include "source.h"
#include "view_memory.h"
#include "views.h"

#define FULL_SAMPLE     32768

enum style { STYLE_WAVE, STYLE_HISTORY, STYLE_X_Y };

static struct reach (*const columns)[LCD_WIDTH] = view_memory.scope;

static enum style style(void)
{
    return view_style(VIEW_SCOPE);
}

/* Each channel has a half of the view */
static struct rect channel_area(struct rect area, int channel)
{
    rect_cut_top(&area, ui_metrics.text);
    return rect_row(area, channel, CHANNELS, ui_metrics.gap);
}

/* ---- the height ---- */

static int magnification = 1;

static int highest_sample(const struct frame *frames, int count)
{
    int highest = 0;

    for (int i = 0; i < count; i++)
        highest = MAX(highest, MAX(abs(frames[i].channel[0]),
                                   abs(frames[i].channel[CHANNELS - 1])));
    return highest;
}

/* Automatic: as large as fits, but never up and down in time with the music:
 * smaller at once, larger only once there has been room for a while */
static void choose_magnification(const struct frame *frames, int count,
                                 int elapsed)
{
    static int roomy_ticks;
    int choice = options.values[OPTION_SCOPE_HEIGHT];

    if (choice != HEIGHT_AUTOMATIC) {
        magnification = 1 << (choice - 1);
        return;
    }

    int height = highest_sample(frames, count) * magnification;
    roomy_ticks = height * 9 / 4 < FULL_SAMPLE ? roomy_ticks + elapsed : 0;
    if (height > FULL_SAMPLE && magnification > 1)
        magnification /= 2;
    else if (roomy_ticks > 2 * HZ && magnification < 16) {
        magnification *= 2;
        roomy_ticks = HZ;
    }
}

/* The height of a sample in area, in 1/16 px */
static int sample_height(struct rect area, int sample)
{
    int reach = UI_SUBPIXELS(area.h - 2) / 2;
    int height = sample * magnification;

    height = ui_clamp(height, -FULL_SAMPLE, FULL_SAMPLE);
    return UI_SUBPIXELS(area.y) + UI_SUBPIXELS(area.h) / 2 -
           height * reach / FULL_SAMPLE;
}

/* ---- the trigger ---- */

#define COMPARED        64              /* samples of the wave looked at */

static int16_t last_shape[COMPARED];    /* the wave that was shown last */

/* The left and right as one, which is where the trigger looks */
static int middle_sample(int index)
{
    const int16_t *channel = workspace.frames[index].channel;

    return (channel[0] + channel[CHANNELS - 1]) / 2;
}

/* How unlike the last wave the one starting at `start` is */
static int difference(int start, int spacing)
{
    int sum = 0;

    for (int i = 0; i < COMPARED; i++)
        sum += abs(middle_sample(start + i * spacing) - last_shape[i]) >> 4;
    return sum;
}

/* Where to start the wave so that it seems to stand still: at a place where
 * it rises through the middle, and of those the one from where it looks most
 * like it did last time */
static int trigger(int shown)
{
    int last_start = SAMPLE_FRAMES - shown - 1, spacing = shown / COMPARED;
    int best = last_start, least = INT_MAX;

    for (int start = 1; start < last_start; start++) {
        if (middle_sample(start - 1) >= 0 || middle_sample(start) < 0)
            continue;
        int unlike = difference(start, spacing);
        if (unlike < least) {
            least = unlike;
            best = start;
        }
    }
    for (int i = 0; i < COMPARED; i++)
        last_shape[i] = middle_sample(best + i * spacing);
    return best;
}

/* ---- the wave ---- */

static int frames_shown(void)
{
    static const uint8_t milliseconds[] = { 5, 10, 20 };
    int frames = source_rate() *
                 milliseconds[options.values[OPTION_SCOPE_TIME]] / 1000;

    /* the rest is for the trigger to search */
    return MIN(frames, SAMPLE_FRAMES * 3 / 4);
}

/* The sample at a time in 1/256 frames */
static int sample_at(int time, int channel)
{
    const struct frame *frame = &workspace.frames[time / 256];
    int before = frame[0].channel[channel];
    int after = frame[1].channel[channel];

    return before + (after - before) * (time % 256) / 256;
}

static struct reach reach_between(int from, int to, int channel)
{
    int start = sample_at(from, channel), end = sample_at(to, channel);
    struct reach reach = { MIN(start, end), MAX(start, end) };

    for (int i = from / 256 + 1; i <= to / 256; i++) {
        int sample = workspace.frames[i].channel[channel];
        reach.low = MIN(reach.low, sample);
        reach.high = MAX(reach.high, sample);
    }
    return reach;
}

/* The columns' new reaches; returns the rows of area that change */
static struct rect take_wave(struct rect area, int channel, int start,
                             int shown)
{
    int low = FULL_SAMPLE - 1, high = -FULL_SAMPLE;

    for (int x = 0; x < area.w; x++) {
        struct reach *reach = &columns[channel][x];
        low = MIN(low, reach->low);
        high = MAX(high, reach->high);
        *reach = reach_between(start * 256 + shown * 256 / area.w * x,
                               start * 256 + shown * 256 / area.w * (x + 1),
                               channel);
        low = MIN(low, reach->low);
        high = MAX(high, reach->high);
    }
    return plot_rows(area, sample_height(area, high) - UI_SUBPIXELS(3),
                     sample_height(area, low) + UI_SUBPIXELS(3));
}

static void wave_update(struct rect area, int elapsed)
{
    int shown = frames_shown(), before = magnification;

    samples_read(workspace.frames, SAMPLE_FRAMES);
    choose_magnification(workspace.frames, SAMPLE_FRAMES, elapsed);
    int start = trigger(shown);
    for (int i = 0; i < CHANNELS; i++) {
        struct rect channel = channel_area(area, i);
        struct rect changed = take_wave(channel, i, start, shown);
        show_changed(changed);
    }
    if (magnification != before)
        ui_redraw();
}

static void draw_grid(struct rect area)
{
    ui_color line = ui_mix(ui_colors.background, ui_colors.outline, 70);

    for (int i = 0; i <= 4; i++) {
        int x = area.x + (area.w - 1) * i / 4;
        int y = area.y + (area.h - 1) * i / 4;
        ui_fill((struct rect){ x, area.y, 1, area.h }, line);
        ui_fill((struct rect){ area.x, y, area.w, 1 },
                i == 2 ? ui_colors.outline : line);
    }
}

/* The line is 2 px thick with a soft glow around it */
static void draw_wave(struct rect area, int channel, ui_color color)
{
    ui_color glow = ui_mix(ui_colors.background, color, 28);
    const int line = UI_SUBPIXELS(1), halo = UI_SUBPIXELS(3);

    for (int x = 0; x < area.w; x++) {
        int top = sample_height(area, columns[channel][x].high);
        int bottom = sample_height(area, columns[channel][x].low);
        if (!UI_SMALL)
            plot_bar(area.x + x, 1, top - halo, bottom + halo, glow);
        plot_bar(area.x + x, 1, top - line, bottom + line, color);
    }
}

/* ---- the history ---- */

static int newest;                      /* its place in the ring */
static int column_ticks;                /* since the newest was started */
static int loudest[CHANNELS];           /* since then */

static int ticks_a_column(void)
{
    static const uint8_t ticks[] = { 6, 3, 2 };

    return ticks[options.values[OPTION_SPEED]];
}

static void add_column(int width)
{
    newest = (newest + 1) % width;
    for (int i = 0; i < CHANNELS; i++) {
        int height = MIN(loudest[i], FULL_SAMPLE - 1);
        columns[i][newest] = (struct reach){ -height, height };
    }
}

static void history_update(struct rect area, int elapsed)
{
    struct loudness loudness[CHANNELS];

    samples_take_loudness(loudness);
    for (int i = 0; i < CHANNELS; i++)
        loudest[i] = MAX(loudest[i], loudness[i].peak);
    column_ticks += elapsed;
    if (column_ticks < ticks_a_column())
        return;

    /* a late frame gets as many columns as it missed */
    for (; column_ticks >= ticks_a_column(); column_ticks -= ticks_a_column())
        add_column(area.w);
    memset(loudest, 0, sizeof(loudest));
    show_changed(area);
}

static void draw_history(struct rect area, int channel)
{
    for (int x = 0; x < area.w; x++) {
        int place = (newest + 1 + x) % area.w;
        int high = columns[channel][place].high;
        int height = UI_SUBPIXELS(area.h / 2) * high / FULL_SAMPLE;
        int middle = UI_SUBPIXELS(area.y) + UI_SUBPIXELS(area.h) / 2;
        plot_bar(area.x + x, 1, middle - height - 8, middle + height + 8,
                 palette_bar(MIN(high * FULL_POSITION / FULL_SAMPLE,
                                 FULL_POSITION)));
    }
}

/* ---- left against right ---- */

#define POINTS_SHOWN    1024

static struct rect square_in(struct rect area)
{
    int size = MIN(area.w, area.h - 2 * ui_metrics.text);

    return rect_centered(area, size, size);
}

static void x_y_update(struct rect area, int elapsed)
{
    int before = magnification;

    samples_read(workspace.frames, POINTS_SHOWN);
    choose_magnification(workspace.frames, POINTS_SHOWN, elapsed);
    show_changed(square_in(area));
    if (magnification != before)
        ui_redraw();
}

static void draw_points(struct rect square)
{
    const int size = UI_SMALL ? 1 : 2;

    for (int i = 0; i < POINTS_SHOWN; i++) {
        struct frame frame = workspace.frames[i];
        /* across is the same as up, turned about the square's middle */
        int across = sample_height(square, -frame.channel[0]) / 16 - square.y;
        int up = sample_height(square, frame.channel[CHANNELS - 1]) / 16;
        ui_fill_alpha((struct rect){ square.x + across, up, size, size },
                      palette_first(), 60 + i * 195 / POINTS_SHOWN);
    }
}

static void draw_x_y(struct rect area)
{
    struct rect square = square_in(area);
    struct rect below = { square.x, rect_bottom(square), square.w,
                          ui_metrics.text };
    struct rect above = { square.x, square.y - ui_metrics.text, square.w,
                          ui_metrics.text };

    draw_grid(square);
    ui_text(below, ui_tr(VISUALIZER_LEFT_CHANNEL), ui_colors.text_dim,
            UI_RIGHT);
    ui_text(above, ui_tr(VISUALIZER_RIGHT_CHANNEL), ui_colors.text_dim,
            UI_LEFT);
    draw_points(square);
}

/* ---- the view ---- */

static void scope_enter(struct rect area)
{
    struct loudness before[CHANNELS];

    (void)area;
    samples_take_loudness(before);      /* what came until now is old */
    memset(loudest, 0, sizeof(loudest));
    memset(&view_memory, 0, sizeof(view_memory));
    memset(&workspace, 0, sizeof(workspace));
    memset(last_shape, 0, sizeof(last_shape));
    newest = column_ticks = 0;
    magnification = 1;
}

static void scope_update(struct rect area, int elapsed)
{
    switch (style()) {
    case STYLE_WAVE:
        wave_update(area, elapsed);
        break;
    case STYLE_HISTORY:
        history_update(area, elapsed);
        break;
    default:
        x_y_update(area, elapsed);
        break;
    }
}

/* What the drawing's width and height stand for */
static void draw_readout(struct rect area)
{
    char text[24];

    if (style() == STYLE_HISTORY)
        rb->snprintf(text, sizeof(text), "%d s",
                     ticks_a_column() * area.w / HZ);
    else if (style() == STYLE_WAVE)
        rb->snprintf(text, sizeof(text), "%d ms, x%d",
                     frames_shown() * 1000 / (int)source_rate(),
                     magnification);
    else
        rb->snprintf(text, sizeof(text), "x%d", magnification);
    plot_readout(area, text);
}

static void draw_channel(struct rect area, int channel)
{
    struct rect previous = ui_clip(area);

    if (style() == STYLE_HISTORY)
        draw_history(area, channel);
    else {
        draw_grid(area);
        draw_wave(area, channel,
                  channel ? palette_second() : palette_first());
    }
    ui_clip_restore(previous);
}

static void scope_draw(struct rect area)
{
    draw_readout(area);
    if (style() == STYLE_X_Y) {
        draw_x_y(area);
        return;
    }
    for (int i = 0; i < CHANNELS; i++) {
        struct rect channel = channel_area(area, i);
        if (ui_visible(channel))
            draw_channel(channel, i);
    }
}

static const ui_text_id styles[] = {
    VISUALIZER_WAVE, VISUALIZER_HISTORY, VISUALIZER_X_Y,
};

const struct view scope_view = {
    .name = "Scope", .title = VISUALIZER_SCOPE,
    .styles = styles, .style_count = ARRAYLEN(styles),
    .enter = scope_enter, .update = scope_update, .draw = scope_draw,
};
