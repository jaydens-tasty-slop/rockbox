/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack on touch players: the notes. The song is one table to drag; a tap
 * on a cell opens the piano and the cell's other values below it.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "touch.h"

enum {
    GUTTER_WIDTH = 24, HEADER_HEIGHT = 26, ROW_HEIGHT = 18, METER_HEIGHT = 3,
    PANEL_ROW = 36,             /* a row of the editing panel */
    PANEL_HEIGHT = 148,
    BOTTOM_BAR = TOUCH_BUTTON_HEIGHT + 8,       /* clear of the Home swipe */
    FLING_TICKS = HZ, FLING_MIN = 80,
};

/* What is below the table */
static enum { SHOW_TOOLS, SHOW_EDITOR, SHOW_SELECTION, SHOW_CHANNEL } mode;

enum {
    ID_START = TOUCH_FIRST_ID, ID_LOOP, ID_FOLLOW, ID_VIEW, ID_SELECT,
    ID_ALL, ID_COPY, ID_CUT, ID_PASTE, ID_CHANGE, ID_DONE,
    ID_MUTE, ID_SOLO, ID_ALL_ON,
    ID_TAB_NOTE, ID_TAB_SOUND, ID_TAB_VOLUME, ID_TAB_EFFECT,
    ID_ROW_UP, ID_ROW_DOWN, ID_CLOSE,
    ID_OCTAVE_DOWN, ID_OCTAVE_UP, ID_NOTE_OFF, ID_CLEAR, ID_PIANO,
    ID_KIND, ID_NONE, ID_EDIT_SOUND,
    ID_SLIDER_A, ID_SLIDER_A_STEPS, ID_SLIDER_B = ID_SLIDER_A_STEPS + 2,
    ID_SLIDER_B_STEPS,
};

static const struct rect whole_screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };

/* ---- the song as one run of lines ---- */

static int first_line_of(int ord)
{
    int line = 0;

    for (int o = 0; o < ord; o++)
        line += pattern_rows(o);
    return line;
}

static int cursor_line(void)
{
    return first_line_of(app.ord) + app.row;
}

static void position_at(int line, int *ord, int *row)
{
    line = CLAMP(line, 0, first_line_of(song.nord) - 1);
    *ord = 0;
    while (line >= pattern_rows(*ord))
        line -= pattern_rows((*ord)++);
    *row = line;
}

/* ---- where things are ---- */

static struct ui_anim scroll;           /* pixels of the song above the table */
static struct ui_anim shift;            /* pixels of channels left of it */

static int panel_height(void)
{
    return mode == SHOW_EDITOR ? PANEL_HEIGHT : BOTTOM_BAR;
}

static struct rect header_area(void)
{
    return (struct rect){ 0, TOUCH_BUTTON_HEIGHT, LCD_WIDTH, HEADER_HEIGHT };
}

static struct rect table_area(void)
{
    struct rect area = whole_screen;

    rect_cut_top(&area, TOUCH_BUTTON_HEIGHT + HEADER_HEIGHT);
    rect_cut_bottom(&area, panel_height());
    return area;
}

static int channel_width(void)
{
    return (LCD_WIDTH - GUTTER_WIDTH) / MIN(cfg.channels, MAX(song.nch, 2));
}

static int farthest_scroll(void)
{
    return MAX(first_line_of(song.nord) * ROW_HEIGHT - table_area().h, 0);
}

static int farthest_shift(void)
{
    return MAX(song.nch * channel_width() - (LCD_WIDTH - GUTTER_WIDTH), 0);
}

static void set_scroll(int pixels)
{
    ui_anim_start(&scroll, 0, CLAMP(pixels, 0, farthest_scroll()), 0,
                  UI_EASE_LINEAR);
}

static void set_shift(int pixels)
{
    ui_anim_start(&shift, 0, CLAMP(pixels, 0, farthest_shift()), 0,
                  UI_EASE_LINEAR);
}

static struct rect line_area(int line)
{
    struct rect table = table_area();
    struct rect r = { 0, table.y + line * ROW_HEIGHT - ui_anim_value(&scroll),
                      LCD_WIDTH, ROW_HEIGHT };

    return rect_intersection(r, table);
}

static bool line_is_in_view(int line)
{
    return line_area(line).h == ROW_HEIGHT;
}

static int channel_x(int channel)
{
    return GUTTER_WIDTH + channel * channel_width() - ui_anim_value(&shift);
}

/* The nearest cell to a point */
static int line_at(int y)
{
    int line = (y - table_area().y + ui_anim_value(&scroll)) / ROW_HEIGHT;

    return CLAMP(line, 0, first_line_of(song.nord) - 1);
}

static int channel_at(int x)
{
    int channel = (x - GUTTER_WIDTH + ui_anim_value(&shift)) /
                  channel_width();

    return CLAMP(channel, 0, song.nch - 1);
}

/* The least scroll that shows the cursor with a line on each side */
void notes_show_cursor(void)
{
    struct rect table = table_area();
    int top = (cursor_line() - 1) * ROW_HEIGHT;
    int bottom = top + 3 * ROW_HEIGHT - table.h;
    int left = app.ch * channel_width();
    int right = left + channel_width() - (LCD_WIDTH - GUTTER_WIDTH);

    set_scroll(CLAMP(ui_anim_value(&scroll), bottom, top));
    set_shift(CLAMP(ui_anim_value(&shift), right, left));
}

/* ---- drawing the table ---- */

/* What each width of channel has room for */
enum detail { NOTE_ONLY, NOTE_AND_SOUND, EVERYTHING };

static enum detail detail_shown(void)
{
    int width = channel_width();

    return width >= 100 ? EVERYTHING : width >= 50 ? NOTE_AND_SOUND
                                                   : NOTE_ONLY;
}

static const int value_x[] = {          /* EVERYTHING's columns */
    [F_NOTE] = 0, [F_INS] = 27, [F_VOL] = 49, [F_FX] = 71,
};

static void draw_values(int x, int y, const struct cell *cell, bool is_muted)
{
    char b[8];
    enum detail detail = detail_shown();
    bool has_effect = cell->fx || cell->param;
    unsigned dim = colour[C_DIM];
    unsigned ink = is_muted ? dim : ins_colour(cell->ins);

    fmt_note(b, cell->note);
    text(x, y, b, !cell->note ? dim
                 : cell->note == NOTE_OFF ? colour[C_OFF] : ink);
    if (detail == NOTE_ONLY)
        return;
    if (cell->ins) {
        fmt_hex2(b, cell->ins);
        text(x + value_x[F_INS], y, b, ink);
    }
    unsigned volume_ink = is_muted ? dim : colour[C_VOL];
    unsigned effect_ink = is_muted ? dim : colour[C_FX];
    if (detail == NOTE_AND_SOUND) {
        int mark = x + value_x[F_INS] + 2 * fnt.w;
        if (cell->vol)
            fill(mark, y, 3, 4, volume_ink);
        if (has_effect)
            fill(mark, y + 6, 3, 4, effect_ink);
        return;
    }
    if (cell->vol) {
        fmt_vol(b, cell->vol);
        text(x + value_x[F_VOL], y, b, volume_ink);
    }
    if (has_effect) {
        fmt_fx(b, cell->fx, cell->param);
        text(x + value_x[F_FX], y, b, effect_ink);
    }
}

static int play_line = -1;              /* the line playing, or -1 */

static unsigned line_colour(int line, int row)
{
    return line == play_line ? colour[C_PLAYROW]
         : row % cfg.bar == 0 ? colour[C_BAR]
         : row % cfg.beat == 0 ? colour[C_BEAT] : colour[C_BG];
}

static void draw_cell(struct rect r, int ord, int row, int channel)
{
    static const struct cell blank;
    const struct cell *cell = cell_at(song.ord[ord], row, channel);
    bool is_cursor = ord == app.ord && row == app.row && channel == app.ch;

    if (pattern_in_mark(ord, row, channel))
        fill(r.x, r.y, r.w, r.h, colour[C_MARK]);
    else if (is_cursor)
        fill(r.x, r.y, r.w, r.h, colour[C_CURROW]);
    vline(r.x, r.y, r.y + r.h - 1, colour[C_LINE]);
    draw_values(r.x + (detail_shown() == NOTE_ONLY ? 2 : 4),
                r.y + (r.h - fnt.h) / 2, cell ? cell : &blank,
                eng_mute[channel]);
    if (is_cursor && !app.marking)
        ui_outline_round(rect_inset(r, 1, 0), 3, 2, colour[C_CURSOR]);
}

static void draw_line(struct rect r, int line, int ord, int row)
{
    char number[4];
    struct rect cells = r;
    struct rect gutter = rect_cut_left(&cells, GUTTER_WIDTH);

    fill(r.x, r.y, r.w, r.h, line_colour(line, row));
    if (cfg.decimal)
        rb->snprintf(number, sizeof(number), "%02d", row % 100);
    else
        fmt_hex2(number, row);
    touch_value(gutter, number, row % cfg.bar == 0 ? colour[C_GUTTERBAR]
                                                   : colour[C_GUTTER]);

    struct rect before = ui_clip(cells);
    for (int ch = channel_at(GUTTER_WIDTH);
         ch < song.nch && channel_x(ch) < LCD_WIDTH; ch++)
        draw_cell((struct rect){ channel_x(ch), r.y, channel_width(), r.h },
                  ord, row, ch);
    ui_clip_restore(before);
    if (row == 0 && ord > 0)            /* a new position */
        fill(0, r.y, LCD_WIDTH, 2, colour[C_GUTTER]);
}

static void draw_table(struct rect table)
{
    bool mirrored = ui_mirror_pause();  /* the same in every language */
    int top = ui_anim_value(&scroll), lines = first_line_of(song.nord);
    int line = top / ROW_HEIGHT, ord, row;
    struct rect before = ui_clip(table);

    position_at(line, &ord, &row);
    for (; line < lines; line++) {
        struct rect r = { 0, table.y + line * ROW_HEIGHT - top, LCD_WIDTH,
                          ROW_HEIGHT };
        if (r.y >= rect_bottom(table))
            break;
        if (ui_visible(r))
            draw_line(r, line, ord, row);
        song_step(&ord, &row, 1);
    }
    ui_clip_restore(before);
    ui_mirror_resume(mirrored);
    if (ui_anim_running(&scroll))
        ui_animate(table);
    if (ui_anim_running(&shift))
        ui_animate(rect_union(table, header_area()));
}

static struct rect meters_area(void)
{
    struct rect header = header_area();

    return rect_cut_bottom(&header, METER_HEIGHT);
}

static void draw_channel_header(struct rect r, int channel)
{
    char number[4];
    bool is_muted = eng_mute[channel];
    bool is_chosen = mode == SHOW_CHANNEL && channel == app.ch;
    struct rect meter = rect_cut_bottom(&r, METER_HEIGHT);
    struct rect face = rect_inset(r, 1, 1);

    ui_fill_round(face, 5, is_chosen ? ui_colors.accent
                                     : ui_colors.surface_high);
    ui_color ink = is_chosen ? ui_colors.on_accent
                 : is_muted ? ui_colors.text_dim : ui_colors.text;
    rb->snprintf(number, sizeof(number), "%d", channel + 1);
    if (is_muted && face.w >= 50) {
        struct rect word = rect_cut_right(&face, 30);
        touch_label(word, ui_tr(ROCKTRACK_CHANNEL_MUTED),
                    is_chosen ? ink : ui_colors.negative);
    } else if (is_muted) {
        fill(face.x + 3, rect_mid_y(face), face.w - 6, 2,
             ui_colors.negative);
    }
    touch_value(face, number, ink);
    meter.w = (meter.w - 2) * eng_peak[channel] / 255;
    meter.x++;
    ui_fill(meter, ui_colors.positive);
}

static void draw_channel_headers(void)
{
    struct rect header = header_area(), channels = header;

    if (!ui_visible(header))
        return;
    bool mirrored = ui_mirror_pause();  /* they are over the table */
    ui_fill(header, ui_colors.surface);
    rect_cut_left(&channels, GUTTER_WIDTH);
    struct rect before = ui_clip(channels);
    for (int ch = channel_at(GUTTER_WIDTH);
         ch < song.nch && channel_x(ch) < LCD_WIDTH; ch++)
        draw_channel_header((struct rect){ channel_x(ch), header.y,
                                           channel_width(), header.h }, ch);
    ui_clip_restore(before);
    /* more channels this way */
    if (ui_anim_value(&shift) > 0)
        ui_icon((struct rect){ 6, header.y, 14, header.h }, UI_ICON_BACK,
                ui_colors.accent);
    if (ui_anim_value(&shift) < farthest_shift())
        ui_icon((struct rect){ LCD_WIDTH - 13, header.y, 12, header.h },
                UI_ICON_FORWARD, ui_colors.accent);
    ui_mirror_resume(mirrored);
}

/* ---- the bars below the table ---- */

static bool following = true;
static enum { DRAG_NONE, DRAG_UNDECIDED, DRAG_SCROLL, DRAG_SIDEWAYS,
              DRAG_MARK } drag;         /* what the finger is doing */

static struct rect bottom_bar(void)
{
    struct rect screen = whole_screen;
    struct rect bar = rect_cut_bottom(&screen, BOTTOM_BAR);

    ui_fill(bar, ui_colors.surface);
    bar.h = TOUCH_BUTTON_HEIGHT;
    return bar;
}

static struct rect follow_area(void)
{
    struct rect bar = { 0, LCD_HEIGHT - BOTTOM_BAR, LCD_WIDTH,
                        TOUCH_BUTTON_HEIGHT };

    return rect_union(rect_column(bar, 2, 6, 0), rect_column(bar, 3, 6, 0));
}

/* The position in view, or playing; a button that follows the playing row */
static void draw_follow_button(void)
{
    struct rect r = follow_area();
    char words[16];
    int ord, row;
    bool is_on = following && cfg.follow && play_line >= 0;

    position_at(play_line >= 0 ? play_line : cursor_line(), &ord, &row);
    ui_target(r, ID_FOLLOW);
    r = rect_inset(r, 2, 2);
    ui_fill_round(r, 6, ui_colors.surface_high);
    if (is_on)
        ui_outline_round(r, 6, 2, ui_colors.accent);
    r = rect_inset(r, 0, 4);
    rb->snprintf(words, sizeof(words), "%02X:%02X", ord, song.ord[ord]);
    touch_value(rect_cut_top(&r, 16), words, ui_colors.text);
    touch_label(r, play_line >= 0 ? ui_tr(ROCKTRACK_FOLLOW) : "POS:PAT",
                is_on ? ui_colors.accent : ui_colors.text_dim);
}

static void draw_tools(void)
{
    struct rect bar = bottom_bar();
    char channels[24];

    rb->snprintf(channels, sizeof(channels), ui_tr(ROCKTRACK_CHANNELS_SHOWN),
                 cfg.channels);
    touch_button(rect_column(bar, 0, 6, 0), ICON_START,
                 ui_tr(ROCKTRACK_GO_TO_START), false, ID_START);
    touch_button(rect_column(bar, 1, 6, 0), ICON_LOOP,
                 ui_tr(ROCKTRACK_LOOP), touch_loop, ID_LOOP);
    draw_follow_button();
    touch_button(rect_column(bar, 4, 6, 0), ICON_VIEW, channels, false,
                 ID_VIEW);
    touch_button(rect_column(bar, 5, 6, 0), ICON_SELECT,
                 ui_tr(ROCKTRACK_SELECT), false, ID_SELECT);
}

struct bar_button { int icon; ui_text_id label; int id; };

static void draw_bar(const struct bar_button *buttons, int count)
{
    struct rect bar = bottom_bar();

    for (int i = 0; i < count; i++)
        touch_button(rect_column(bar, i, count, 0), buttons[i].icon,
                     ui_tr(buttons[i].label), false, buttons[i].id);
}

static void draw_selection_bar(void)
{
    static const struct bar_button buttons[] = {
        { ICON_SELECT, ROCKTRACK_SELECT_ALL, ID_ALL },
        { ICON_COPY, ROCKTRACK_SELECT_COPY, ID_COPY },
        { ICON_CUT, ROCKTRACK_SELECT_CUT, ID_CUT },
        { ICON_PASTE, ROCKTRACK_SELECT_PASTE, ID_PASTE },
        { UI_ICON_EDIT, ROCKTRACK_SELECT_CHANGE, ID_CHANGE },
        { UI_ICON_CHECK, ROCKTRACK_SELECT_DONE, ID_DONE },
    };

    draw_bar(buttons, ARRAYLEN(buttons));
}

static void draw_channel_bar(void)
{
    const struct bar_button buttons[] = {
        { ICON_MUTE, eng_mute[app.ch] ? ROCKTRACK_UNMUTE : ROCKTRACK_MUTE,
          ID_MUTE },
        { ICON_SOLO, ROCKTRACK_SOLO, ID_SOLO },
        { UI_ICON_CHECK, ROCKTRACK_ALL_ON, ID_ALL_ON },
        { UI_ICON_CLOSE, ROCKTRACK_CLOSE_CHANNEL, ID_DONE },
    };

    draw_bar(buttons, ARRAYLEN(buttons));
}

/* ---- the editing panel ---- */

/* How an effect's number is set: as a whole, or its two digits apart */
static const struct effect {
    uint8_t fx;
    bool two_values;
    uint8_t max;
    ui_text_id name;
} effects[] = {
    { 0, true, 15, ROCKTRACK_ARPEGGIO },
    { 1, false, 255, ROCKTRACK_SLIDE_UP },
    { 2, false, 255, ROCKTRACK_SLIDE_DOWN },
    { 3, false, 255, ROCKTRACK_GLIDE_TO_NOTE },
    { 4, true, 15, ROCKTRACK_VIBRATO },
    { 5, true, 15, ROCKTRACK_GLIDE_AND_VOLUME },
    { 6, true, 15, ROCKTRACK_VIBRATO_AND_VOLUME },
    { 7, true, 15, ROCKTRACK_TREMOLO },
    { 8, false, 255, ROCKTRACK_PAN },
    { 9, false, 255, ROCKTRACK_START_IN_SAMPLE },
    { 10, true, 15, ROCKTRACK_VOLUME_SLIDE },
    { 11, false, 255, ROCKTRACK_JUMP },
    { 12, false, 64, ROCKTRACK_SET_VOLUME },
    { 13, true, 15, ROCKTRACK_PATTERN_BREAK },
    { 14, true, 15, ROCKTRACK_FINE_EFFECTS },
    { 15, false, 255, ROCKTRACK_SPEED_OR_TEMPO },
    { 16, false, 64, ROCKTRACK_GLOBAL_VOLUME },
    { 17, true, 15, ROCKTRACK_GLOBAL_VOLUME_SLIDE },
    { 20, false, 31, ROCKTRACK_KEY_OFF },
    { 21, false, 255, ROCKTRACK_ENVELOPE_POSITION },
    { 25, true, 15, ROCKTRACK_PAN_SLIDE },
    { 27, true, 15, ROCKTRACK_RETRIGGER },
    { 29, true, 15, ROCKTRACK_TREMOR },
    { 33, true, 15, ROCKTRACK_EXTRA_FINE_SLIDE },
};

/* The volume column's commands, after "Set volume" */
static const ui_text_id volume_kinds[] = {
    ROCKTRACK_SET_VOLUME, ROCKTRACK_VOLUME_SLIDE_DOWN,
    ROCKTRACK_VOLUME_SLIDE_UP, ROCKTRACK_FINE_VOLUME_DOWN,
    ROCKTRACK_FINE_VOLUME_UP, ROCKTRACK_VIBRATO_SPEED, ROCKTRACK_VIBRATO,
    ROCKTRACK_PAN, ROCKTRACK_PAN_SLIDE_LEFT, ROCKTRACK_PAN_SLIDE_RIGHT,
    ROCKTRACK_GLIDE_TO_NOTE,
};

static int tab = ID_TAB_NOTE;
static struct ui_slider slider_a = { .step = 1, .id = ID_SLIDER_A };
static struct ui_slider slider_b = { .step = 1, .id = ID_SLIDER_B };

static struct cell cursor_cell(void)
{
    return pattern_get_cell(song.ord[app.ord], app.row, app.ch);
}

static void change_cell(const struct cell *cell)
{
    pattern_set_cell(song.ord[app.ord], app.row, app.ch, cell);
}

static int effect_index(int fx)
{
    for (int i = 0; i < (int)ARRAYLEN(effects); i++)
        if (effects[i].fx == fx)
            return i;
    return 0;
}

/* The cell's effect, or the last one used where it has none */
static struct cell with_effect(struct cell cell)
{
    if (!cell.fx && !cell.param) {
        cell.fx = app.pen_fx;
        cell.param = app.pen_param;
    }
    return cell;
}

/* The volume column as one of volume_kinds[] and its number */
static void split_volume(int volume, int *kind, int *amount)
{
    int index = volume_index(volume ? volume : app.pen_vol);

    *kind = index <= 64 ? 0 : 1 + (index - 65) / 16;
    *amount = index <= 64 ? index : (index - 65) % 16;
}

static int joined_volume(int kind, int amount)
{
    return volume_value(kind == 0 ? MIN(amount, 64)
                                  : 65 + (kind - 1) * 16 + MIN(amount, 15));
}

static void draw_tab(struct rect r, const char *label, const char *value,
                     ui_color ink, int id)
{
    bool is_on = tab == id;

    ui_target(r, id);
    r = rect_inset(r, 1, 1);
    ui_fill_round(r, 6, is_on ? ui_colors.accent
                  : ui_is_pressed(id) ? ui_colors.surface_high
                                      : ui_colors.background);
    if (is_on)
        ink = ui_colors.on_accent;
    r = rect_inset(r, 0, 5);
    touch_label(rect_cut_top(&r, TOUCH_LABEL_HEIGHT), label,
                is_on ? ink : ui_colors.text_dim);
    touch_value(r, value, ink);
}

static void draw_tabs(struct rect r, const struct cell *cell)
{
    char value[8];
    const int count = 7;
    bool mirrored = ui_mirror_pause();  /* in the order of the columns */

    fmt_note(value, cell->note);
    draw_tab(rect_column(r, 0, count, 0), "NOTE", value,
             ins_colour(cell->ins), ID_TAB_NOTE);
    fmt_hex2(value, cell->ins ? cell->ins : app.cur_ins);
    draw_tab(rect_column(r, 1, count, 0), "INS", value,
             cell->ins ? ins_colour(cell->ins) : ui_colors.text_dim,
             ID_TAB_SOUND);
    fmt_vol(value, cell->vol);
    draw_tab(rect_column(r, 2, count, 0), "VOL", value, colour[C_VOL],
             ID_TAB_VOLUME);
    fmt_fx(value, cell->fx, cell->param);
    draw_tab(rect_column(r, 3, count, 0), "FX", value, colour[C_FX],
             ID_TAB_EFFECT);
    touch_button(rect_column(r, 4, count, 0), UI_ICON_UP,
                 ui_tr(ROCKTRACK_ROW_UP), false, ID_ROW_UP);
    touch_button(rect_column(r, 5, count, 0), UI_ICON_DOWN,
                 ui_tr(ROCKTRACK_ROW_DOWN), false, ID_ROW_DOWN);
    touch_button(rect_column(r, 6, count, 0), UI_ICON_CLOSE,
                 ui_tr(ROCKTRACK_CLOSE_EDITOR), false, ID_CLOSE);
    ui_mirror_resume(mirrored);
}

static void draw_note_tab(struct rect area, const struct cell *cell)
{
    struct rect tools = rect_cut_top(&area, PANEL_ROW);
    char octave[8];
    bool mirrored = ui_mirror_pause();  /* as on a piano: lower to the left */

    rb->snprintf(octave, sizeof(octave), "OCT %d", touch_octave);
    ui_icon_button(rect_inset(rect_column(tools, 0, 5, 0), 2, 2),
                   UI_ICON_MINUS, UI_SECONDARY, ID_OCTAVE_DOWN);
    touch_label(rect_column(tools, 1, 5, 0), octave, ui_colors.text);
    ui_icon_button(rect_inset(rect_column(tools, 2, 5, 0), 2, 2),
                   UI_ICON_PLUS, UI_SECONDARY, ID_OCTAVE_UP);
    ui_button(rect_inset(rect_column(tools, 3, 5, 0), 2, 2),
              ui_tr(ROCKTRACK_NOTE_OFF), UI_SECONDARY, ID_NOTE_OFF);
    ui_icon_button(rect_inset(rect_column(tools, 4, 5, 0), 2, 2),
                   UI_ICON_TRASH, UI_SECONDARY, ID_CLEAR);
    touch_piano(area, ID_PIANO, cell->note);
    ui_mirror_resume(mirrored);
}

/* What the value is, a button that lists the others, and None */
static void draw_kind_row(struct rect r, const char *kind, bool has_value)
{
    struct rect none = rect_cut_right(&r, 56);

    ui_button(rect_inset(r, 2, 2), kind, UI_SECONDARY, ID_KIND);
    if (has_value)
        ui_button(rect_inset(none, 2, 2), ui_tr(ROCKTRACK_NO_VALUE),
                  UI_NEGATIVE, ID_NONE);
}

static void draw_sound_tab(struct rect area, const struct cell *cell)
{
    int ins = cell->ins ? cell->ins : app.cur_ins;
    const struct instr *in = song.ins[ins - 1];

    slider_a.min = 1;
    slider_a.max = MAX(song.nins, 1);
    slider_a.value = ins;
    touch_slider(rect_inset(rect_cut_top(&area, PANEL_ROW + 2), 2, 1),
                 &slider_a, ID_SLIDER_A_STEPS);
    draw_kind_row(rect_cut_top(&area, PANEL_ROW),
                  in ? in->name : ui_tr(ROCKTRACK_NO_SOUND), cell->ins);
    ui_button(rect_inset(rect_cut_top(&area, PANEL_ROW), 2, 2),
              ui_tr(ROCKTRACK_EDIT_SOUND), UI_SECONDARY, ID_EDIT_SOUND);
}

static void draw_volume_tab(struct rect area, const struct cell *cell)
{
    char description[80];
    int kind, amount;

    split_volume(cell->vol, &kind, &amount);
    slider_a.min = 0;
    slider_a.max = kind == 0 ? 64 : 15;
    slider_a.value = amount;
    touch_slider(rect_inset(rect_cut_top(&area, PANEL_ROW + 2), 2, 1),
                 &slider_a, ID_SLIDER_A_STEPS);
    if (cell->vol)
        describe_vol(description, sizeof(description), cell->vol);
    else
        rb->strlcpy(description, ui_tr(ROCKTRACK_OWN_VOLUME),
                    sizeof(description));
    ui_text(rect_cut_top(&area, PANEL_ROW - 6), description,
            ui_colors.text_dim, UI_CENTER);
    draw_kind_row(rect_cut_top(&area, PANEL_ROW),
                  ui_tr(volume_kinds[kind]), cell->vol);
}

static void draw_effect_tab(struct rect area, const struct cell *cell)
{
    struct cell shown = with_effect(*cell);
    const struct effect *effect = &effects[effect_index(shown.fx)];
    bool has_effect = cell->fx || cell->param;
    char description[80];

    slider_a.min = slider_b.min = 0;
    slider_a.max = slider_b.max = effect->max;
    slider_a.value = effect->two_values ? shown.param >> 4 : shown.param;
    slider_b.value = shown.param & 15;
    touch_slider(rect_inset(rect_cut_top(&area, PANEL_ROW), 2, 1), &slider_a,
                 ID_SLIDER_A_STEPS);
    struct rect second = rect_cut_top(&area, PANEL_ROW);
    if (effect->two_values)
        touch_slider(rect_inset(second, 2, 1), &slider_b, ID_SLIDER_B_STEPS);
    describe_fx(description, sizeof(description), shown.fx, shown.param);
    draw_kind_row(rect_cut_top(&area, PANEL_ROW),
                  has_effect ? description : ui_tr(ROCKTRACK_CHOOSE_EFFECT),
                  has_effect);
}

static void draw_editor(void)
{
    struct rect screen = whole_screen;
    struct rect panel = rect_cut_bottom(&screen, PANEL_HEIGHT);
    struct cell cell = cursor_cell();

    ui_fill(panel, ui_colors.surface);
    draw_tabs(rect_cut_top(&panel, TOUCH_BUTTON_HEIGHT), &cell);
    switch (tab) {
    case ID_TAB_NOTE: draw_note_tab(panel, &cell); break;
    case ID_TAB_SOUND: draw_sound_tab(panel, &cell); break;
    case ID_TAB_VOLUME: draw_volume_tab(panel, &cell); break;
    case ID_TAB_EFFECT: draw_effect_tab(panel, &cell); break;
    }
}

static void notes_draw(void)
{
    struct rect screen = whole_screen;

    touch_bar(&screen);
    draw_channel_headers();
    draw_table(table_area());
    switch (mode) {
    case SHOW_TOOLS: draw_tools(); break;
    case SHOW_EDITOR: draw_editor(); break;
    case SHOW_SELECTION: draw_selection_bar(); break;
    case SHOW_CHANNEL: draw_channel_bar(); break;
    }
}

/* ---- changing cells ---- */

static void show(int new_mode)
{
    mode = new_mode;
    app.marking = false;
    if (mode == SHOW_EDITOR)
        notes_show_cursor();
    else
        set_scroll(ui_anim_value(&scroll));     /* the table has grown */
}

static void step_cursor(int rows)
{
    pattern_move_rows(rows);
    notes_show_cursor();
}

static void enter_note(int note)
{
    struct cell cell = cursor_cell();

    cell.note = note;
    cell.ins = note == NOTE_OFF ? 0 : app.cur_ins;
    change_cell(&cell);
    if (note != NOTE_OFF)
        app.pen_note = note;
    step_cursor(cfg.editstep);
}

static void clear_note(void)
{
    struct cell cell = cursor_cell();

    cell.note = cell.ins = cell.vol = 0;
    change_cell(&cell);
    step_cursor(cfg.editstep);
}

static void set_sound(int index)
{
    struct cell cell = cursor_cell();

    app.cur_ins = index + 1;
    bool has_note = cell.note && cell.note != NOTE_OFF;
    if (has_note || cell.ins) {         /* else it is for the next note */
        cell.ins = app.cur_ins;
        change_cell(&cell);
    }
    if (has_note)
        app_preview(cell.ins, cell.note);
}

static void set_volume(int kind, int amount)
{
    struct cell cell = cursor_cell();

    cell.vol = app.pen_vol = joined_volume(kind, amount);
    change_cell(&cell);
}

static void set_volume_kind(int kind)
{
    set_volume(kind, kind == 0 ? 64 : 4);
}

static void set_effect(int fx, int param)
{
    struct cell cell = cursor_cell();

    cell.fx = app.pen_fx = fx;
    cell.param = app.pen_param = param;
    change_cell(&cell);
}

static void set_effect_kind(int index)
{
    const struct effect *effect = &effects[index];
    int param = with_effect(cursor_cell()).param;

    if (!effect->two_values)
        param = MIN(param, effect->max);
    set_effect(effect->fx, param);
}

static void clear_value(void)
{
    struct cell cell = cursor_cell();

    if (tab == ID_TAB_SOUND)
        cell.ins = 0;
    else if (tab == ID_TAB_VOLUME)
        cell.vol = 0;
    else
        cell.fx = cell.param = 0;
    change_cell(&cell);
}

static void draw_volume_row(struct rect r, int index, bool focused)
{
    (void)focused;
    ui_text(r, ui_tr(volume_kinds[index]), ui_colors.text, UI_LEFT);
}

static void draw_effect_row(struct rect r, int index, bool focused)
{
    char letters[4];

    (void)focused;
    fmt_fx(letters, effects[index].fx, 1);
    letters[1] = '\0';
    touch_value(rect_cut_left(&r, 16), letters, colour[C_FX]);
    rect_cut_left(&r, ui_metrics.gap);
    ui_text(r, ui_tr(effects[index].name), ui_colors.text, UI_LEFT);
}

static void choose_kind(void)
{
    struct cell cell = cursor_cell();
    int kind, amount;

    switch (tab) {
    case ID_TAB_SOUND:
        touch_choose_sound(set_sound);
        break;
    case ID_TAB_VOLUME:
        split_volume(cell.vol, &kind, &amount);
        touch_choose(&(struct touch_choice){
            .title = ui_tr(LANG_VOLUME), .count = ARRAYLEN(volume_kinds),
            .selected = kind, .draw_row = draw_volume_row,
            .chosen = set_volume_kind,
        });
        break;
    default:
        touch_choose(&(struct touch_choice){
            .title = ui_tr(ROCKTRACK_EFFECT), .count = ARRAYLEN(effects),
            .selected = effect_index(with_effect(cell).fx),
            .draw_row = draw_effect_row, .chosen = set_effect_kind,
        });
        break;
    }
}

/* true: a slider used the event */
static bool slider_event(const struct ui_event *event)
{
    if (tab == ID_TAB_NOTE)
        return false;
    int before_a = slider_a.value, before_b = slider_b.value;
    struct cell cell = with_effect(cursor_cell());
    const struct effect *effect = &effects[effect_index(cell.fx)];
    bool used = touch_slider_event(&slider_a, ID_SLIDER_A_STEPS, event);

    if (!used && tab == ID_TAB_EFFECT && effect->two_values)
        used = touch_slider_event(&slider_b, ID_SLIDER_B_STEPS, event);
    if (slider_a.value == before_a && slider_b.value == before_b)
        return used;

    int kind, amount;
    switch (tab) {
    case ID_TAB_SOUND:
        set_sound(slider_a.value - 1);
        break;
    case ID_TAB_VOLUME:
        split_volume(cell.vol, &kind, &amount);
        set_volume(kind, slider_a.value);
        break;
    default:
        set_effect(cell.fx, effect->two_values
                            ? slider_a.value << 4 | slider_b.value
                            : slider_a.value);
        break;
    }
    return used;
}

static bool editor_action(int id)
{
    switch (id) {
    case ID_TAB_NOTE: case ID_TAB_SOUND: case ID_TAB_VOLUME:
    case ID_TAB_EFFECT:
        tab = id;
        return true;
    case ID_ROW_UP: step_cursor(-1); return true;
    case ID_ROW_DOWN: step_cursor(1); return true;
    case ID_CLOSE: show(SHOW_TOOLS); return true;
    case ID_OCTAVE_DOWN: touch_change_octave(-1); return true;
    case ID_OCTAVE_UP: touch_change_octave(1); return true;
    case ID_NOTE_OFF: enter_note(NOTE_OFF); return true;
    case ID_CLEAR: clear_note(); return true;
    case ID_KIND: choose_kind(); return true;
    case ID_NONE: clear_value(); return true;
    case ID_EDIT_SOUND: {
        const struct ui_event to_sound = {
            .type = UI_ACTIVATE, .target = BAR_SOUND,
        };
        return touch_bar_event(&to_sound);
    }
    default: return false;
    }
}

static bool editor_event(const struct ui_event *event)
{
    if (tab == ID_TAB_NOTE) {
        int note = touch_piano_event(ID_PIANO, event);
        if (note > 0) {
            enter_note(note);
            ui_redraw();        /* not only the key */
        }
        if (note)
            return true;
    }
    if (slider_event(event))
        return true;
    if (event->type == UI_ACTIVATE_LONG &&
        (event->target == ID_ROW_UP || event->target == ID_ROW_DOWN ||
         event->target == ID_CLEAR)) {
        touch_repeat(event->target);
        return true;
    }
    return event->type == UI_ACTIVATE && editor_action(event->target);
}

/* ---- marks ---- */

static void change_block(void)
{
    static const ui_text_id changes[] = {
        ROCKTRACK_CLEAR, ROCKTRACK_SEMITONE_UP, ROCKTRACK_SEMITONE_DOWN,
        ROCKTRACK_OCTAVE_UP, ROCKTRACK_OCTAVE_DOWN, ROCKTRACK_INTERPOLATE,
        ROCKTRACK_USE_SOUND,
    };
    const char *texts[ARRAYLEN(changes)];
    static const uint8_t ops[] = { MK_CLEAR, MK_UP1, MK_DOWN1, MK_UP12,
                                   MK_DOWN12, MK_INTERP, MK_SETINS };

    ui_tr_all(texts, changes, ARRAYLEN(changes));
    int chosen = ui_choose(ui_tr(ROCKTRACK_MARKED_BLOCK), texts,
                           ARRAYLEN(changes), -1);

    if (chosen >= 0)
        pattern_mark_op(ops[chosen]);
}

static void mark(int ord, int row0, int channel0, int row1, int channel1)
{
    app.marking = true;
    app.mark_ord = app.ord = ord;
    app.mark_row0 = row0;
    app.mark_ch0 = channel0;
    app.row = row1;
    app.ch = channel1;
}

static bool selection_action(int id)
{
    bool needs_mark = id == ID_COPY || id == ID_CUT || id == ID_CHANGE;

    if (needs_mark && !app.marking) {
        ui_toast(ui_tr(ROCKTRACK_DRAG_FIRST));
        return true;
    }
    switch (id) {
    case ID_ALL:
        mark(app.ord, 0, 0, pattern_rows(app.ord) - 1, song.nch - 1);
        return true;
    case ID_COPY: pattern_mark_op(MK_COPY); return true;
    case ID_CUT: pattern_mark_op(MK_CUT); return true;
    case ID_PASTE: pattern_mark_op(MK_PASTE); return true;
    case ID_CHANGE: change_block(); return true;
    case ID_DONE: show(SHOW_TOOLS); return true;
    default: return false;
    }
}

/* ---- playing ---- */

/* The table turns like a page: the playing line moves down it, and only when
 * it reaches the end is the whole table drawn again */
static void keep_play_line_in_view(void)
{
    if (!cfg.follow || !following || line_is_in_view(play_line) ||
        mode == SHOW_EDITOR || mode == SHOW_SELECTION ||
        drag != DRAG_NONE || ui_anim_running(&scroll))
        return;
    set_scroll((play_line - 1) * ROW_HEIGHT);
    ui_redraw_rect(table_area());
}

/* ---- the tools and the channels ---- */

static void go_to_start(void)
{
    int mode_playing = eng_mode();

    app.ord = app.row = 0;
    notes_show_cursor();
    if (mode_playing != PLAY_STOP) {
        eng_play(mode_playing, 0, 0);
        notes_play_started();
    }
}

static void toggle_loop(void)
{
    int ord, row;

    touch_loop = !touch_loop;
    if (eng_mode() == PLAY_STOP)
        return;
    eng_pos(&ord, &row);
    eng_play(touch_loop ? PLAY_PATTERN : PLAY_SONG, ord, row);
}

/* 8, 4 or 2 channels; the same one stays at the left */
static void change_view(void)
{
    int left = channel_at(GUTTER_WIDTH + channel_width() / 2);

    cfg.channels = cfg.channels >= 8 ? 4 : cfg.channels >= 4 ? 2 : 8;
    set_shift(left * channel_width());
}

static bool tools_action(int id)
{
    switch (id) {
    case ID_START: go_to_start(); return true;
    case ID_LOOP: toggle_loop(); return true;
    case ID_FOLLOW:
        following = !following;
        if (play_line >= 0)
            keep_play_line_in_view();
        ui_redraw();
        return true;
    case ID_VIEW: change_view(); return true;
    case ID_SELECT:
        show(SHOW_SELECTION);
        ui_toast(ui_tr(ROCKTRACK_DRAG_TO_MARK));
        return true;
    default: return false;
    }
}

static bool channel_action(int id)
{
    switch (id) {
    case ID_MUTE: eng_mute[app.ch] = !eng_mute[app.ch]; return true;
    case ID_SOLO: app_solo(app.ch); return true;
    case ID_ALL_ON: app_solo(-1); return true;
    case ID_DONE: show(SHOW_TOOLS); return true;
    default: return false;
    }
}

/* ---- the finger on the table ---- */

static int drag_scroll, drag_shift;     /* where they were */
static int finger_x, finger_y;
static int mark_ord, mark_row, mark_channel;    /* where a mark begins */

static void finger_down(const struct ui_event *event)
{
    struct rect touchable = rect_union(table_area(), header_area());

    drag = DRAG_NONE;
    if (event->target || !rect_contains(touchable, event->x, event->y))
        return;
    /* it stops a moving table */
    set_scroll(ui_anim_value(&scroll));
    set_shift(ui_anim_value(&shift));
    drag = DRAG_UNDECIDED;
    drag_scroll = scroll.to;
    drag_shift = shift.to;
    position_at(line_at(event->y), &mark_ord, &mark_row);
    mark_channel = channel_at(event->x);
}

static bool is_on_cells(int x, int y)
{
    return x >= GUTTER_WIDTH && rect_contains(table_area(), x, y);
}

static void mark_to_finger(void)
{
    int ord, row;
    struct rect table = table_area();

    position_at(line_at(CLAMP(finger_y, table.y, rect_bottom(table) - 1)),
                &ord, &row);
    /* a mark stays within its pattern */
    if (ord != mark_ord)
        row = ord < mark_ord ? 0 : pattern_rows(mark_ord) - 1;
    mark(mark_ord, mark_row, mark_channel, row, channel_at(finger_x));
}

static void decide_drag(const struct ui_event *event)
{
    bool is_upright = abs(event->y - event->start_y) >=
                      abs(event->x - event->start_x);

    if (mode == SHOW_SELECTION && is_on_cells(event->start_x, event->start_y))
        drag = DRAG_MARK;
    else
        drag = is_upright ? DRAG_SCROLL : DRAG_SIDEWAYS;
    if (drag == DRAG_SCROLL && following) {
        following = false;
        if (mode == SHOW_TOOLS)
            ui_redraw_rect(follow_area());
    }
    if (drag == DRAG_MARK)
        touch_wake();
}

static bool finger_moved(const struct ui_event *event)
{
    if (drag == DRAG_NONE)
        return false;
    if (drag == DRAG_UNDECIDED)
        decide_drag(event);
    finger_x = event->x;
    finger_y = event->y;
    switch (drag) {
    case DRAG_SCROLL:
        set_scroll(drag_scroll + event->start_y - event->y);
        ui_redraw_rect(table_area());
        break;
    case DRAG_SIDEWAYS:
        set_shift(drag_shift + event->start_x - event->x);
        ui_redraw_rect(rect_union(table_area(), header_area()));
        break;
    default:
        mark_to_finger();
        ui_redraw_rect(table_area());
        break;
    }
    return true;
}

static void fling(const struct ui_event *event)
{
    int from = ui_anim_value(&scroll);
    int to = CLAMP(from - event->velocity_y / 3, 0, farthest_scroll());

    if (abs(event->velocity_y) >= FLING_MIN)
        ui_anim_start(&scroll, from, to, FLING_TICKS, UI_EASE_OUT);
}

/* To a whole channel, on in the way the finger went */
static void settle_sideways(const struct ui_event *event)
{
    int width = channel_width(), from = ui_anim_value(&shift);
    int aim = from - event->velocity_x / 4;
    int to = CLAMP((aim + width / 2) / width * width, 0, farthest_shift());

    ui_anim_start(&shift, from, to, HZ / 4, UI_EASE_OUT);
}

static bool finger_up(const struct ui_event *event)
{
    int was = drag;

    drag = DRAG_NONE;
    if (was == DRAG_SCROLL)
        fling(event);
    else if (was == DRAG_SIDEWAYS)
        settle_sideways(event);
    else
        return was == DRAG_MARK;
    ui_redraw_rect(rect_union(table_area(), header_area()));
    return true;
}

/* In the widest view a value's own tab opens */
static void choose_tab(int x)
{
    int within = x - channel_x(app.ch);

    if (detail_shown() != EVERYTHING)
        return;
    tab = within < value_x[F_INS] ? ID_TAB_NOTE
        : within < value_x[F_VOL] ? ID_TAB_SOUND
        : within < value_x[F_FX] ? ID_TAB_VOLUME : ID_TAB_EFFECT;
}

static void tap_cell(int x, int y)
{
    position_at(line_at(y), &app.ord, &app.row);
    if (x < GUTTER_WIDTH)
        return;
    app.ch = channel_at(x);
    if (mode == SHOW_SELECTION) {
        mark(app.ord, app.row, app.ch, app.row, app.ch);
        return;
    }
    struct cell cell = cursor_cell();
    if (cell.ins)
        app.cur_ins = cell.ins;
    if (cell.note && cell.note != NOTE_OFF) {
        touch_octave = (cell.note - 1) / 12;
        if (eng_mode() == PLAY_STOP)
            app_preview(app.cur_ins, cell.note);
    }
    choose_tab(x);
    show(SHOW_EDITOR);
}

static void tap_channel(int x)
{
    app.ch = channel_at(x);
    eng_mute[app.ch] = !eng_mute[app.ch];
    show(SHOW_CHANNEL);
}

static bool tapped(const struct ui_event *event)
{
    if (rect_contains(table_area(), event->x, event->y))
        tap_cell(event->x, event->y);
    else if (rect_contains(header_area(), event->x, event->y) &&
             event->x >= GUTTER_WIDTH)
        tap_channel(event->x);
    else
        return false;
    return true;
}

/* ---- the clock ---- */

void notes_play_position(int *ord, int *row)
{
    if (line_is_in_view(cursor_line())) {
        *ord = app.ord;
        *row = app.row;
    } else {
        position_at(line_at(table_area().y + ROW_HEIGHT / 2), ord, row);
    }
}

void notes_play_started(void)
{
    following = true;
}

static void playing_line_moved(int line)
{
    static int shown_ord = -1;
    int ord = -1, row;
    bool changed_state = (line < 0) != (play_line < 0);

    ui_redraw_rect(line_area(play_line));
    play_line = line;
    ui_redraw_rect(line_area(play_line));
    if (changed_state)
        ui_redraw();
    if (line < 0)
        return;
    keep_play_line_in_view();
    position_at(line, &ord, &row);
    if (ord != shown_ord && mode == SHOW_TOOLS)
        ui_redraw_rect(follow_area());
    shown_ord = ord;
}

/* A mark's finger at the table's edge scrolls it */
static void scroll_while_marking(void)
{
    struct rect table = table_area();
    int step = finger_y < table.y + ROW_HEIGHT / 2 ? -ROW_HEIGHT / 2
             : finger_y >= rect_bottom(table) - ROW_HEIGHT / 2
             ? ROW_HEIGHT / 2 : 0;

    if (drag != DRAG_MARK || !step)
        return;
    set_scroll(scroll.to + step);
    mark_to_finger();
    ui_redraw_rect(table);
}

void notes_poll(bool meters_moved)
{
    int ord, row, line = -1;

    if (eng_mode() != PLAY_STOP) {
        eng_pos(&ord, &row);
        if (ord < song.nord && row < pattern_rows(ord))
            line = first_line_of(ord) + row;
    }
    if (line != play_line)
        playing_line_moved(line);
    if (meters_moved)
        ui_redraw_rect(meters_area());
    scroll_while_marking();
}

bool notes_is_marking(void)
{
    return drag == DRAG_MARK;
}

/* ---- the screen ---- */

/* Another song */
void notes_reset(void)
{
    mode = SHOW_TOOLS;
    tab = ID_TAB_NOTE;
    play_line = -1;
    following = true;
    set_scroll(0);
    set_shift(0);
    notes_show_cursor();
}

static void notes_enter(void)
{
    app.view = VIEW_PATTERN;
    pattern_clamp();
    drag = DRAG_NONE;
    cfg.channels = cfg.channels >= 8 ? 8 : cfg.channels >= 4 ? 4 : 2;
    set_scroll(ui_anim_value(&scroll));
    set_shift(ui_anim_value(&shift));
}

static bool go_back(void)
{
    if (mode != SHOW_TOOLS) {
        show(SHOW_TOOLS);
        return true;
    }
    touch_close_song();
    return false;
}

static bool notes_action(int id)
{
    switch (mode) {
    case SHOW_SELECTION: return selection_action(id);
    case SHOW_CHANNEL: return channel_action(id);
    default: return tools_action(id);
    }
}

static bool notes_event(const struct ui_event *event)
{
    if (touch_bar_event(event))
        return true;
    if (mode == SHOW_EDITOR && editor_event(event))
        return true;
    switch (event->type) {
    case UI_KEY_BACK: return go_back();
    case UI_TOUCH_DOWN: finger_down(event); return false;
    case UI_TOUCH_DRAG: return finger_moved(event);
    case UI_TOUCH_UP: return finger_up(event);
    case UI_TOUCH_TAP: return tapped(event);
    case UI_ACTIVATE: return notes_action(event->target);
    default: return false;
    }
}

/* Marking and moving to earlier channels begin at the left too */
static bool notes_owns_drag(int x, int y)
{
    return is_on_cells(x, y) &&
           (mode == SHOW_SELECTION || ui_anim_value(&shift) > 0);
}

const struct ui_screen notes_screen = {
    .name = "notes", .enter = notes_enter, .draw = notes_draw,
    .event = notes_event, .owns_drag = notes_owns_drag, .keep_awake = true,
};
