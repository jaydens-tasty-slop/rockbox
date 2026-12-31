/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack on touch players: the song, a list of positions with their
 * patterns, and its settings on a screen of their own.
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
    ID_SETTINGS = TOUCH_FIRST_ID, ID_PATTERN, ID_PATTERN_STEPS,
    ID_OPEN = ID_PATTERN_STEPS + 2, ID_REPEAT, ID_REMOVE, ID_CLONE, ID_NEW,
    ID_POSITIONS = 100,
};

enum { TITLE_HEIGHT = 34, ROW_HEIGHT = 32,
       PANEL_HEIGHT = 2 * TOUCH_BUTTON_HEIGHT + 12 };

/* ---- the list of positions ---- */

static int lowest_note, highest_note;   /* the sketches' range */
static int play_position = -1;

static void draw_position(struct rect r, int index, bool focused)
{
    int pattern = song.ord[index];
    bool is_chosen = index == app.sline;
    char number[4];

    (void)focused;
    r = rect_inset(r, -ui_metrics.gap, 1);      /* the row's whole width */
    if (is_chosen || index == play_position)
        ui_fill_round(r, 5, index == play_position ? colour[C_PLAYROW]
                                                   : colour[C_CURROW]);
    if (is_chosen)
        ui_outline_round(r, 5, 2, ui_colors.accent);
    fmt_hex2(number, index);
    touch_value(rect_cut_left(&r, 28), number,
                index == song.restart ? colour[C_GUTTERBAR]
                                      : colour[C_GUTTER]);
    fmt_hex2(number, pattern);
    touch_value(rect_cut_left(&r, 24), number,
                pattern_blank(pattern) ? colour[C_DIM] : colour[C_TEXT]);
    r = rect_inset(r, 4, 5);
    int width = MAX(r.w / song.nch, 2);
    for (int ch = 0; ch < song.nch && (ch + 1) * width <= r.w; ch++)
        pattern_sketch(pattern, r.x + ch * width, r.y, width - 1, r.h, ch,
                       lowest_note, highest_note);
}

static struct ui_list positions = {
    .draw_row = draw_position, .first_id = ID_POSITIONS,
    .row_height = ROW_HEIGHT,
};

/* ---- drawing ---- */

static struct ui_slider pattern_slider = {
    .step = 1, .id = ID_PATTERN,
};

static void draw_title(struct rect r)
{
    char facts[32];

    r = rect_inset(r, 2, 2);
    ui_target(r, ID_SETTINGS);
    ui_fill_round(r, 6, ui_is_pressed(ID_SETTINGS) ? ui_colors.outline
                                                   : ui_colors.surface_high);
    r = rect_inset(r, 8, 0);
    ui_icon(rect_cut_right(&r, 18), UI_ICON_SETTINGS, ui_colors.text);
    rb->snprintf(facts, sizeof(facts), "%d BPM", song.bpm);
    ui_text(rect_cut_right(&r, ui_text_width(facts) + 8), facts,
            ui_colors.text_dim, UI_LEFT);
    ui_text(r, song.name[0] ? song.name : ui_tr(ROCKTRACK_UNTITLED),
            ui_colors.text,
            UI_LEFT);
}

static void draw_panel(struct rect panel)
{
    static const struct { int icon; ui_text_id label; int id; } buttons[] = {
        { UI_ICON_EDIT, ROCKTRACK_POSITION_OPEN, ID_OPEN },
        { ICON_REPEAT, ROCKTRACK_POSITION_REPEAT, ID_REPEAT },
        { ICON_COPY, ROCKTRACK_POSITION_CLONE, ID_CLONE },
        { UI_ICON_PLUS, ROCKTRACK_POSITION_NEW, ID_NEW },
        { UI_ICON_TRASH, ROCKTRACK_POSITION_REMOVE, ID_REMOVE },
    };
    int highest = song_used_patterns();
    char label[32];

    ui_fill(panel, ui_colors.surface);
    struct rect row = rect_inset(rect_cut_top(&panel, TOUCH_BUTTON_HEIGHT),
                                 2, 2);
    rb->snprintf(label, sizeof(label), ui_tr(ROCKTRACK_PATTERN_NUMBER),
                 song.ord[app.sline]);
    touch_label(rect_cut_left(&row, 70), label, ui_colors.text);
    pattern_slider.value = song.ord[app.sline];
    pattern_slider.max = MIN(MAX(highest, pattern_slider.value + 1),
                             MAX_PAT - 1);
    touch_slider(row, &pattern_slider, ID_PATTERN_STEPS);

    row = rect_cut_top(&panel, TOUCH_BUTTON_HEIGHT);
    for (int i = 0; i < (int)ARRAYLEN(buttons); i++)
        touch_button(rect_column(row, i, ARRAYLEN(buttons), 0),
                     buttons[i].icon, ui_tr(buttons[i].label), false,
                     buttons[i].id);
}

static void song_draw(void)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };

    touch_bar(&screen);
    draw_title(rect_cut_top(&screen, TITLE_HEIGHT));
    draw_panel(rect_cut_bottom(&screen, PANEL_HEIGHT));
    positions.count = song.nord;
    ui_list(rect_inset(screen, 2, 0), &positions);
}

/* ---- events ---- */

static struct rect position_area(int index)
{
    struct rect r = positions.area;

    r.y += index * ROW_HEIGHT - ui_anim_value(&positions.scroll);
    r.h = ROW_HEIGHT;
    return rect_intersection(r, positions.area);
}

void song_poll(void)
{
    int ord = -1, row;

    if (eng_mode() != PLAY_STOP)
        eng_pos(&ord, &row);
    if (ord == play_position)
        return;
    if ((ord < 0) != (play_position < 0))
        ui_redraw();                    /* the Play button too */
    ui_redraw_rect(position_area(play_position));
    play_position = ord;
    ui_redraw_rect(position_area(play_position));
}

static void change_order(int op)
{
    songview_op(op);
    song_note_range(&lowest_note, &highest_note);
    positions.count = song.nord;
    ui_list_show(&positions, app.sline);
}

static bool song_action(int id)
{
    switch (id) {
    case ID_SETTINGS:
        ui_push(&song_settings_screen);
        return true;
    case ID_OPEN:
        app.ord = app.sline;
        app.row = 0;
        touch_show_notes();
        return true;
    case ID_REPEAT: change_order(0); return true;
    case ID_REMOVE: change_order(1); return true;
    case ID_CLONE: change_order(2); return true;
    case ID_NEW: change_order(3); return true;
    default:
        if (id < ID_POSITIONS)
            return false;
        app.sline = id - ID_POSITIONS;
        return true;
    }
}

static bool song_event(const struct ui_event *event)
{
    if (touch_bar_event(event))
        return true;
    if (event->type == UI_KEY_BACK) {
        touch_show_notes();
        return true;
    }
    if (event->type == UI_ACTIVATE && song_action(event->target))
        return true;
    int before = pattern_slider.value;
    if (touch_slider_event(&pattern_slider, ID_PATTERN_STEPS, event)) {
        if (pattern_slider.value != before) {
            order_set_pattern(app.sline, pattern_slider.value);
            app_changed();
        }
        return true;
    }
    return ui_list_event(&positions, event);
}

static void song_enter(void)
{
    app.view = VIEW_SONG;
    app.sline = CLAMP(app.sline, 0, song.nord - 1);
    song_note_range(&lowest_note, &highest_note);
    positions.count = song.nord;
    positions.selected = app.sline;
    positions.area.h = 0;               /* opens at the selected one */
    play_position = -1;
}

const struct ui_screen song_screen = {
    .name = "song", .enter = song_enter, .draw = song_draw,
    .event = song_event, .keep_awake = true,
};

/* ---- the settings ---- */

enum { SET_TEMPO, SET_SPEED, SET_CHANNELS, SET_RESTART, SETTINGS };
enum { ID_TITLE = 1, ID_SETTING = 10, IDS_EACH = 3 };

static struct ui_slider sliders[SETTINGS] = {
    [SET_TEMPO] = { .min = 32, .max = 255, .step = 1 },
    [SET_SPEED] = { .min = 1, .max = 31, .step = 1 },
    [SET_CHANNELS] = { .min = 1, .max = MAX_CH, .step = 1 },
    [SET_RESTART] = { .min = 0, .step = 1 },
};

static int setting(int index)
{
    switch (index) {
    case SET_TEMPO: return song.bpm;
    case SET_SPEED: return song.speed;
    case SET_CHANNELS: return song.nch;
    default: return song.restart;
    }
}

static void change_setting(int index, int value)
{
    switch (index) {
    case SET_TEMPO: song.bpm = value; break;
    case SET_SPEED: song.speed = value; break;
    case SET_CHANNELS:
        if (!song_change_channels(value))
            return;
        pattern_clamp();
        break;
    default: song.restart = value; break;
    }
    app_changed();
}

static void settings_draw(void)
{
    static const ui_text_id labels[SETTINGS] = {
        [SET_TEMPO] = ROCKTRACK_SONG_TEMPO, [SET_SPEED] = ROCKTRACK_SONG_SPEED,
        [SET_CHANNELS] = ROCKTRACK_SONG_CHANNELS,
        [SET_RESTART] = ROCKTRACK_SONG_LOOP,
    };
    struct rect area = ui_screen_area();
    char label[64];

    ui_header(&area, ui_tr(ROCKTRACK_SONG), false);
    struct rect title = rect_cut_top(&area, TOUCH_BUTTON_HEIGHT);
    ui_button(title, song.name[0] ? song.name : ui_tr(ROCKTRACK_NAME_SONG),
              UI_SECONDARY, ID_TITLE);
    for (int i = 0; i < SETTINGS; i++) {
        struct rect r = rect_row(area, i, SETTINGS, 2);
        int id = ID_SETTING + i * IDS_EACH;

        rb->snprintf(label, sizeof(label), ui_tr(labels[i]), setting(i));
        struct rect control = rect_cut_bottom(&r, 36);
        ui_text(r, label, ui_colors.text, UI_LEFT);
        if (i == SET_RESTART)
            sliders[i].max = song.nord - 1;
        sliders[i].value = setting(i);
        sliders[i].id = id + 2;
        touch_slider(control, &sliders[i], id);
    }
}

static void rename_song(void)
{
    char name[sizeof(song.name)];

    rb->strlcpy(name, song.name, sizeof(name));
    if (!rb->kbd_input(name, sizeof(name), NULL)) {
        rb->strlcpy(song.name, name, sizeof(song.name));
        app_changed();
    }
}

static bool settings_event(const struct ui_event *event)
{
    if (event->type == UI_TOUCH_UP || event->type == UI_KEY_BACK)
        touch_repeat(0);
    if (event->type == UI_ACTIVATE && event->target == ID_TITLE) {
        touch_run_core(rename_song);
        return true;
    }
    for (int i = 0; i < SETTINGS; i++) {
        if (!touch_slider_event(&sliders[i], ID_SETTING + i * IDS_EACH,
                                event))
            continue;
        if (sliders[i].value != setting(i))
            change_setting(i, sliders[i].value);
        return true;
    }
    return false;
}

const struct ui_screen song_settings_screen = {
    .name = "song settings", .draw = settings_draw, .event = settings_event,
    .keep_awake = true,
};
