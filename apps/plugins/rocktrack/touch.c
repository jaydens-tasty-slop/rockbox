/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * RockTrack on touch players: the start screen, the menu, the bar at the top,
 * and the controls the screens share.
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
#include "lib/appearance.h"
#include "lib/ui/ui_files.h"
#include "lib/ui/ui_internal.h"

#ifdef YP3_VARIANT_T28M
UI_STRIP_ROWS(8);               /* its texts leave room for no more */
#else
UI_STRIP_ROWS(11);              /* the instruments fill the memory */
#endif

enum { POLLS_PER_SECOND = 25, REPEATS_PER_SECOND = 8 };

int touch_octave = 4;
bool touch_loop;

/* ---- pictures ---- */

static const struct ui_stroke song_strokes[] = {
    { 10, 20, 26, 20 }, { 42, 20, 90, 20 }, { 10, 50, 26, 50 },
    { 42, 50, 90, 50 }, { 10, 80, 26, 80 }, { 42, 80, 90, 80 },
};
static const struct ui_stroke wave_strokes[] = {
    { 6, 50, 24, 50 }, { 24, 50, 24, 18 }, { 24, 18, 50, 18 },
    { 50, 18, 50, 82 }, { 50, 82, 76, 82 }, { 76, 82, 76, 50 },
    { 76, 50, 94, 50 },
};
static const struct ui_stroke loop_strokes[] = {
    { 14, 55, 14, 30 }, { 14, 30, 82, 30 }, { 66, 14, 82, 30 },
    { 82, 30, 66, 46 }, { 86, 48, 86, 74 }, { 86, 74, 18, 74 },
    { 34, 58, 18, 74 }, { 18, 74, 34, 90 },
};
static const struct ui_stroke start_strokes[] = {
    { 16, 14, 16, 86 }, { 90, 50, 36, 50 }, { 36, 50, 58, 28 },
    { 36, 50, 58, 72 },
};
static const struct ui_stroke view_strokes[] = {
    { 10, 14, 90, 14 }, { 90, 14, 90, 86 }, { 90, 86, 10, 86 },
    { 10, 86, 10, 14 }, { 37, 14, 37, 86 }, { 63, 14, 63, 86 },
};
static const struct ui_stroke select_strokes[] = {
    { 12, 12, 34, 12 }, { 12, 12, 12, 34 }, { 66, 12, 88, 12 },
    { 88, 12, 88, 34 }, { 12, 66, 12, 88 }, { 12, 88, 34, 88 },
    { 88, 66, 88, 88 }, { 66, 88, 88, 88 }, { 40, 50, 60, 50 },
    { 50, 40, 50, 60 },
};
static const struct ui_stroke copy_strokes[] = {
    { 34, 34, 90, 34 }, { 90, 34, 90, 90 }, { 90, 90, 34, 90 },
    { 34, 90, 34, 34 }, { 66, 10, 10, 10 }, { 10, 10, 10, 66 },
};
static const struct ui_stroke cut_strokes[] = {
    { 22, 8, 66, 66 }, { 78, 8, 34, 66 }, { 34, 66, 20, 76 },
    { 20, 76, 26, 92 }, { 26, 92, 40, 84 }, { 40, 84, 34, 66 },
    { 66, 66, 80, 76 }, { 80, 76, 74, 92 }, { 74, 92, 60, 84 },
    { 60, 84, 66, 66 },
};
static const struct ui_stroke paste_strokes[] = {
    { 14, 18, 86, 18 }, { 86, 18, 86, 92 }, { 86, 92, 14, 92 },
    { 14, 92, 14, 18 }, { 36, 8, 64, 8 }, { 50, 36, 50, 74 },
    { 34, 58, 50, 74 }, { 66, 58, 50, 74 },
};
static const struct ui_stroke mute_strokes[] = {
    { 10, 38, 28, 38 }, { 28, 38, 50, 18 }, { 50, 18, 50, 82 },
    { 50, 82, 28, 62 }, { 28, 62, 10, 62 }, { 10, 62, 10, 38 },
    { 66, 38, 90, 62 }, { 90, 38, 66, 62 },
};
static const struct ui_stroke solo_strokes[] = {
    { 10, 38, 28, 38 }, { 28, 38, 50, 18 }, { 50, 18, 50, 82 },
    { 50, 82, 28, 62 }, { 28, 62, 10, 62 }, { 10, 62, 10, 38 },
    { 66, 36, 72, 50 }, { 72, 50, 66, 64 }, { 82, 24, 92, 50 },
    { 92, 50, 82, 76 },
};
static const struct ui_stroke repeat_strokes[] = {
    { 10, 14, 90, 14 }, { 90, 14, 90, 42 }, { 90, 42, 10, 42 },
    { 10, 42, 10, 14 }, { 50, 56, 50, 92 }, { 32, 74, 68, 74 },
};

static const struct { const struct ui_stroke *strokes; int count; } pictures[] =
{
#define PICTURE(icon, name) \
    [icon - UI_ICON_COUNT] = { name ## _strokes, ARRAYLEN(name ## _strokes) }
    PICTURE(ICON_SONG, song), PICTURE(ICON_WAVE, wave),
    PICTURE(ICON_LOOP, loop), PICTURE(ICON_START, start),
    PICTURE(ICON_VIEW, view), PICTURE(ICON_SELECT, select),
    PICTURE(ICON_COPY, copy), PICTURE(ICON_CUT, cut),
    PICTURE(ICON_PASTE, paste), PICTURE(ICON_MUTE, mute),
    PICTURE(ICON_SOLO, solo), PICTURE(ICON_REPEAT, repeat),
#undef PICTURE
};

static void draw_icon(struct rect r, int icon, ui_color color)
{
    if (icon < UI_ICON_COUNT)
        ui_icon(r, icon, color);
    else
        ui_strokes(r, pictures[icon - UI_ICON_COUNT].strokes,
                   pictures[icon - UI_ICON_COUNT].count, 2, color);
}

/* ---- buttons ---- */

#ifdef TEXTS_STAY_ENGLISH
#define has_small_capitals(label) true
#define draw_label_in_font(area, label, color) ((void)0)
#else
/* The font of the small capitals has the letters of Western Europe only */
static bool has_small_capitals(const char *label)
{
    while ((unsigned char)*label < 0xc4 && *label)
        label++;
    return !*label;
}

#define LEAST_PERCENT 64        /* of its width: the font can still be read */

/* As narrow as it has to be */
static void draw_label_in_font(struct rect r, const char *label,
                               ui_color color)
{
    int width = ui_text_width(label);
    int percent = MIN(r.w * 100 / MAX(width, 1), 100);

    ui_log_text(percent < LEAST_PERCENT ? "cut" : "text", label);
    ui_text_line_narrow(r.x + (r.w - width * percent / 100) / 2,
                        r.y + (r.h - ui_metrics.text) / 2, label, percent,
                        color);
}

#endif

void touch_label(struct rect r, const char *label, ui_color color)
{
    int width, height;

    if (!ui_visible(r))
        return;
    if (!has_small_capitals(label)) {
        draw_label_in_font(r, label, color);
        return;
    }
    rb->font_getstringsize(label, &width, &height, FONT_SYSFIXED);
    ui_log_text(width > r.w + 1 ? "cut" : "text", label);
    ui_text_run(r.x + (r.w - width) / 2, r.y + (r.h - height) / 2, label,
                FONT_SYSFIXED, false, color);
}

void touch_value(struct rect r, const char *value, ui_color color)
{
    /* the last letter's gap doesn't count */
    if (ui_visible(r))
        text(r.x + (r.w - text_width(value) + 2) / 2,
             r.y + (r.h - fnt.h) / 2, value, color);
}

void touch_button(struct rect r, int icon, const char *label, bool is_on,
                  int id)
{
    ui_color color = is_on ? ui_colors.on_accent : ui_colors.text;
    const int size = 18;

    ui_target(r, id);
    if (!ui_visible(r))
        return;
    r = rect_inset(r, 1, 1);
    if (is_on || ui_is_pressed(id))
        ui_fill_round(r, 6, is_on ? ui_colors.accent
                                  : ui_colors.surface_high);
    if (ui_is_focused(id))
        ui_outline_round(r, 6, 2, ui_colors.accent);
    struct rect words = rect_cut_bottom(&r, has_small_capitals(label)
                                            ? TOUCH_LABEL_HEIGHT + 5
                                            : MIN(ui_metrics.text,
                                                  r.h - size));
    draw_icon(rect_centered(r, size, size), icon, color);
    touch_label(words, label, color);
}

/* ---- the bar at the top ---- */

void touch_bar(struct rect *screen)
{
    struct rect bar = rect_cut_top(screen, TOUCH_BUTTON_HEIGHT);
    bool playing = eng_mode() != PLAY_STOP;
    const struct { int icon; const char *label; bool is_on; int id; } keys[] = {
        { playing ? UI_ICON_STOP : UI_ICON_PLAY,
          ui_tr(playing ? ROCKTRACK_BAR_STOP : ROCKTRACK_BAR_PLAY), false,
          BAR_PLAY },
        { UI_ICON_NOTE, ui_tr(ROCKTRACK_BAR_NOTES), app.view == VIEW_PATTERN,
          BAR_NOTES },
        { ICON_SONG, ui_tr(ROCKTRACK_BAR_SONG), app.view == VIEW_SONG,
          BAR_SONG },
        { ICON_WAVE, ui_tr(ROCKTRACK_BAR_SOUND), app.view == VIEW_INSTR,
          BAR_SOUND },
        { UI_ICON_UNDO, ui_tr(ROCKTRACK_BAR_UNDO), false, BAR_UNDO },
        { UI_ICON_MORE, ui_tr(ROCKTRACK_BAR_MENU), false, UI_ID_MENU },
    };

    ui_fill(bar, ui_colors.surface);
    for (int i = 0; i < (int)ARRAYLEN(keys); i++)
        touch_button(rect_column(bar, i, ARRAYLEN(keys), 0), keys[i].icon,
                     keys[i].label, keys[i].is_on, keys[i].id);
}

static void show_view(int view)
{
    static const struct ui_screen *const screens[VIEW_COUNT] = {
        [VIEW_PATTERN] = &notes_screen, [VIEW_SONG] = &song_screen,
        [VIEW_INSTR] = &sound_screen,
    };

    if (view == VIEW_SONG && app.view != VIEW_SONG)
        app.sline = app.ord;
    if (app.view == VIEW_SONG && view != VIEW_SONG && app.ord != app.sline) {
        app.ord = app.sline;            /* to the position chosen there */
        app.row = 0;
        notes_show_cursor();
    }
    app.view = view;
    ui_replace(screens[view]);
}

void touch_show_notes(void)
{
    show_view(VIEW_PATTERN);
    notes_show_cursor();
}

static void play_or_stop(void)
{
    int ord = MAX(app.sline, 0), row = 0;

    if (eng_mode() != PLAY_STOP) {
        eng_stop();
        return;
    }
    if (app.view != VIEW_SONG)
        notes_play_position(&ord, &row);
    if (touch_loop)
        eng_play(PLAY_PATTERN, ord, 0);
    else
        eng_play(PLAY_SONG, ord, row);
    notes_play_started();
    touch_wake();
}

static void undo_or_redo(bool (*step)(void), int nothing)
{
    if (!step()) {
        ui_toast(ui_tr(nothing));
        return;
    }
    app_after_undo();
    app.sline = CLAMP(app.sline, 0, song.nord - 1);
    if (undo_where.kind == U_CELL)
        notes_show_cursor();
}

/* ---- the menu ---- */

static void redo(void)
{
    undo_or_redo(undo_redo, ROCKTRACK_NOTHING_TO_REDO);
}

static void insert_row(void) { pattern_insert_row(1); }
static void delete_row(void) { pattern_insert_row(-1); }

static void new_sound(void) { instr_op(0); }
static void copy_sound(void) { instr_op(1); }
static void load_sound(void) { instr_op(2); }

static void delete_sound(void)
{
    if (instr_current() && app_confirm(ui_tr(ROCKTRACK_ASK_DELETE_SOUND),
                                       instr_current()->name))
        instr_op(3);
}

static void save(void) { app_save(false); }
static void save_as(void) { app_save(true); }

/* Another song: its notes, from the top */
static void show_new_song(bool is_open)
{
    if (is_open) {
        touch_show_notes();
        notes_reset();
    }
}

static void open_song(void) { show_new_song(app_open()); }
static void new_song(void) { show_new_song(app_new_song()); }
static void open_demo(void) { show_new_song(app_demos()); }

static void choose_appearance(void)
{
    if (appearance_menu()) {
        ui_theme_load();
        draw_init(cfg.textsize);
    }
}

#define EVERYWHERE (-1)

static const struct { ui_text_id label; int view; void (*run)(void); }
entries[] = {
    { ROCKTRACK_INSERT_ROW, VIEW_PATTERN, insert_row },
    { ROCKTRACK_DELETE_ROW, VIEW_PATTERN, delete_row },
    { ROCKTRACK_PATTERN_LENGTH, VIEW_PATTERN, app_pattern_length },
    { ROCKTRACK_RENAME_SOUND, VIEW_INSTR, instr_rename },
    { ROCKTRACK_NEW_SOUND, VIEW_INSTR, new_sound },
    { ROCKTRACK_COPY_SOUND, VIEW_INSTR, copy_sound },
    { ROCKTRACK_LOAD_WAV, VIEW_INSTR, load_sound },
    { ROCKTRACK_DELETE_SOUND, VIEW_INSTR, delete_sound },
    { ROCKTRACK_REDO, EVERYWHERE, redo },
    { LANG_SAVE, EVERYWHERE, save },
    { ROCKTRACK_SAVE_AS, EVERYWHERE, save_as },
    { ROCKTRACK_OPEN_SONG, EVERYWHERE, open_song },
    { ROCKTRACK_NEW_SONG, EVERYWHERE, new_song },
    { ROCKTRACK_DEMO_SONGS, EVERYWHERE, open_demo },
    { ROCKTRACK_EXPORT_WAV, EVERYWHERE, app_export_wav },
    { ROCKTRACK_EXPORT_MIDI, EVERYWHERE, app_export_midi },
    { ROCKTRACK_SETUP, EVERYWHERE, app_setup_menu },
    { UI_APPEARANCE, EVERYWHERE, choose_appearance },
    { UI_HELP, EVERYWHERE, app_help },
    { UI_ABOUT, EVERYWHERE, app_about },
};

void touch_run_core(void (*function)(void))
{
    ui_palette_lend();
    rb->viewportmanager_theme_enable(SCREEN_MAIN, true, NULL);
    function();
    rb->viewportmanager_theme_undo(SCREEN_MAIN, false);
    ui_palette_load();
    rb->lcd_setfont(FONT_UI);
    ui_forget_presses();        /* USB or switching off may wait among them */
    ui_redraw();
    touch_wake();               /* an export leaves the meters up */
}

static void open_menu(void)
{
    const char *labels[ARRAYLEN(entries)];
    int numbers[ARRAYLEN(entries)], count = 0;

    for (int i = 0; i < (int)ARRAYLEN(entries); i++)
        if (entries[i].view == EVERYWHERE || entries[i].view == app.view) {
            labels[count] = ui_tr(entries[i].label);
            numbers[count++] = i;
        }
    int chosen = ui_choose(RT_TITLE, labels, count, -1);
    if (chosen >= 0)
        touch_run_core(entries[numbers[chosen]].run);
}

/* ---- holding a button ---- */

static int repeating;                   /* a target's id, or 0 */
static long next_repeat;

void touch_repeat(int id)
{
    repeating = id;
    next_repeat = *rb->current_tick;
    touch_wake();
}

static void repeat_if_held(void)
{
    struct ui_event event = { .type = UI_ACTIVATE, .target = repeating };

    if (!repeating || TIME_BEFORE(*rb->current_tick, next_repeat))
        return;
    next_repeat = *rb->current_tick + HZ / REPEATS_PER_SECOND;
    if (ui_current()->event(&event))
        ui_redraw();
}

/* ---- the piano ---- */

static struct { struct rect area; int note; } piano;

/* Semitones of the white keys, and of the black key after each (0: none) */
static const uint8_t white_keys[7] = { 0, 2, 4, 5, 7, 9, 11 };
static const uint8_t black_keys[7] = { 1, 3, 0, 6, 8, 10, 0 };

static struct rect white_key(int index)
{
    /* the edge left around the keys shows on a light background */
    bool mirrored = ui_mirror_pause();
    struct rect key = rect_column(rect_inset(piano.area, 1, 1), index, 7, 1);

    ui_mirror_resume(mirrored);
    return key;
}

static struct rect black_key(int index)
{
    int width = piano.area.w / 11;

    return (struct rect){ rect_right(white_key(index)) - width / 2,
                          piano.area.y, width, piano.area.h * 55 / 100 };
}

static int piano_note(int semitone)
{
    return 1 + touch_octave * 12 + semitone;
}

static int note_at(int x, int y)
{
    for (int i = 0; i < 7; i++)
        if (black_keys[i] && rect_contains(black_key(i), x, y))
            return piano_note(black_keys[i]);
    int index = (x - piano.area.x) * 7 / piano.area.w;
    return piano_note(white_keys[CLAMP(index, 0, 6)]);
}

static void draw_key(struct rect key, int note, int marked, ui_color color)
{
    ui_color ink = ins_colour(app.cur_ins);

    if (note == piano.note)
        color = ui_colors.accent;
    ui_fill_round(key, 3, color);
    if (note == marked)
        ui_circle(rect_mid_x(key), rect_bottom(key) - 20, 4, ink);
}

void touch_piano(struct rect r, int id, int marked)
{
    const ui_color ivory = 0xF2EEE6, ebony = 0x20242A;

    piano.area = r;
    ui_target(r, id);
    if (!ui_visible(r))
        return;
    ui_fill(r, 0x8A8780);
    for (int i = 0; i < 7; i++)
        draw_key(white_key(i), piano_note(white_keys[i]), marked, ivory);
    for (int i = 0; i < 7; i++)
        if (black_keys[i])
            draw_key(black_key(i), piano_note(black_keys[i]), marked, ebony);
    char name[4];
    fmt_note(name, piano_note(0));
    struct rect first = white_key(0);
    touch_label(rect_cut_bottom(&first, TOUCH_LABEL_HEIGHT + 4), name,
                0x5A5750);
}

static void press_key(int note)
{
    if (note == piano.note)
        return;
    piano.note = note;
    app_preview(app.cur_ins, note);
    ui_redraw_rect(piano.area);
}

/* The sound goes on for the rest of its shortest time (app_preview_poll()) */
static int lift_key(void)
{
    int note = piano.note;

    piano.note = 0;
    ui_redraw_rect(piano.area);
    return note;
}

int touch_piano_event(int id, const struct ui_event *event)
{
    switch (event->type) {
    case UI_TOUCH_DOWN:
        if (event->target != id)
            return 0;
        press_key(note_at(event->x, event->y));
        return TOUCH_PIANO_BUSY;
    case UI_TOUCH_DRAG:                 /* slide along the keys */
        if (!piano.note)
            return 0;
        if (rect_contains(piano.area, event->x, event->y))
            press_key(note_at(event->x, event->y));
        return TOUCH_PIANO_BUSY;
    case UI_TOUCH_UP:
        return piano.note ? lift_key() : 0;
    case UI_ACTIVATE:
        return event->target == id && piano.note ? lift_key() : 0;
    case UI_ACTIVATE_LONG:              /* held: sounds until it lifts */
        return event->target == id ? TOUCH_PIANO_BUSY : 0;
    default:
        return 0;
    }
}

void touch_change_octave(int by)
{
    touch_octave = CLAMP(touch_octave + by, 0, 7);
}

/* ---- the slider ---- */

void touch_slider(struct rect r, struct ui_slider *slider, int first_id)
{
    bool mirrored = ui_mirror_pause();

    ui_icon_button(rect_cut_left(&r, TOUCH_BUTTON_HEIGHT), UI_ICON_MINUS,
                   UI_SECONDARY, first_id);
    ui_icon_button(rect_cut_right(&r, TOUCH_BUTTON_HEIGHT), UI_ICON_PLUS,
                   UI_SECONDARY, first_id + 1);
    ui_slider(rect_inset(r, 4, 0), slider);
    ui_mirror_resume(mirrored);
}

bool touch_slider_event(struct ui_slider *slider, int first_id,
                        const struct ui_event *event)
{
    bool is_step = event->target == first_id || event->target == first_id + 1;

    if (is_step && event->type == UI_ACTIVATE) {
        int step = event->target == first_id ? -slider->step : slider->step;
        slider->value = CLAMP(slider->value + step, slider->min, slider->max);
        return true;
    }
    if (is_step && event->type == UI_ACTIVATE_LONG) {
        touch_repeat(event->target);
        return true;
    }
    return ui_slider_event(slider, event);
}

/* ---- choosing from a list ---- */

enum { ID_NEW = 1, ID_CHOICES = 10 };

static struct touch_choice choice;
static struct ui_list choice_list;

static void choice_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header_action(&area, choice.title, false,
                     choice.can_add_sound ? UI_ICON_PLUS : UI_ICON_NONE,
                     ID_NEW);
    ui_list(area, &choice_list);
}

static bool choice_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return ui_list_event(&choice_list, event);
    if (event->target == ID_NEW) {
        new_sound();
        ui_pop();
        choice.chosen(app.cur_ins - 1);
        return true;
    }
    ui_pop();
    choice.chosen(event->target - ID_CHOICES);
    return true;
}

static const struct ui_screen choice_screen = {
    .name = "choice", .draw = choice_draw, .event = choice_event,
    .keep_awake = true,
};

void touch_choose(const struct touch_choice *new_choice)
{
    choice = *new_choice;
    choice_list = (struct ui_list){
        .count = choice.count, .selected = choice.selected,
        .draw_row = choice.draw_row, .first_id = ID_CHOICES,
        .row_height = TOUCH_BUTTON_HEIGHT,
    };
    ui_push(&choice_screen);
}

static void draw_sound_row(struct rect r, int index, bool focused)
{
    const struct instr *in = song.ins[index];
    char number[4];

    (void)focused;
    fmt_hex2(number, index + 1);
    touch_value(rect_cut_left(&r, 24), number, ins_colour(index + 1));
    rect_cut_left(&r, ui_metrics.gap);
    ui_text(r, in ? in->name : ui_tr(ROCKTRACK_NO_SOUND),
            index + 1 == app.cur_ins ? ui_colors.accent : ui_colors.text,
            UI_LEFT);
}

void touch_choose_sound(void (*chosen)(int index))
{
    touch_choose(&(struct touch_choice){
        .title = ui_tr(ROCKTRACK_SOUNDS), .count = MAX(song.nins, 1),
        .selected = app.cur_ins - 1, .draw_row = draw_sound_row,
        .chosen = chosen, .can_add_sound = true,
    });
}

/* ---- every event, and the clock ---- */

bool touch_bar_event(const struct ui_event *event)
{
    if (event->type == UI_TOUCH_DOWN || event->type == UI_TOUCH_UP ||
        event->type == UI_KEY_BACK) {
        repeating = 0;
        undo_begin();
    }
    if (event->type == UI_TOUCH_DOWN || event->type == UI_KEY_BACK)
        piano.note = 0;         /* Back took the finger's last touch */
    if (event->type == UI_ACTIVATE && !repeating)
        undo_begin();

    if (event->type == UI_KEY_MENU) {
        open_menu();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    switch (event->target) {
    case BAR_PLAY:
        play_or_stop();
        return true;
    case BAR_NOTES:
        show_view(VIEW_PATTERN);
        return true;
    case BAR_SONG:
        show_view(VIEW_SONG);
        return true;
    case BAR_SOUND:
        show_view(VIEW_INSTR);
        return true;
    case BAR_UNDO:
        undo_or_redo(undo_undo, ROCKTRACK_NOTHING_TO_UNDO);
        return true;
    default:
        return false;
    }
}

void touch_wake(void)
{
    ui_set_poll_rate(POLLS_PER_SECOND);
}

static void poll(void)
{
    static bool every_other;
    bool playing = eng_mode() != PLAY_STOP;
    bool sounding = app_preview_poll(piano.note != 0);

    every_other = !every_other;
    bool meters = every_other && app_meters_fall();
    if (playing)
        rb->reset_poweroff_timer();
    repeat_if_held();
    if (ui_current() == &notes_screen)
        notes_poll(meters);
    else if (ui_current() == &song_screen)
        song_poll();
    if (!playing && !sounding && !repeating && !notes_is_marking() &&
        every_other && !meters)
        ui_set_poll_rate(0);
}

/* ---- the start screen ---- */

static const struct { ui_text_id label; enum ui_icon icon; } start_rows[] = {
    { ROCKTRACK_RESUME, UI_ICON_PLAY }, { ROCKTRACK_NEW_SONG, UI_ICON_PLUS },
    { ROCKTRACK_OPEN_SONG, UI_ICON_FOLDER },
    { ROCKTRACK_DEMO_SONGS, UI_ICON_STAR },
    { ROCKTRACK_SETUP, UI_ICON_SETTINGS }, { UI_HELP, UI_ICON_LIGHT },
    { UI_ABOUT, UI_ICON_NOTE },
};
enum { START_RESUME, START_NEW, START_OPEN, START_DEMOS, START_SETUP,
       START_HELP, START_ABOUT };

static bool can_resume;

static void draw_start_row(struct rect r, int index, bool focused)
{
    bool is_off = index == START_RESUME && !can_resume;

    (void)focused;
    ui_list_row(r, start_rows[index].icon, ui_tr(start_rows[index].label),
                is_off ? ui_tr(ROCKTRACK_NOTHING_YET) : NULL);
}

static struct ui_list start_list = {
    .count = ARRAYLEN(start_rows), .draw_row = draw_start_row, .first_id = 1,
};

static void start_enter(void)
{
    ui_file_recover(RT_AUTOSAVE);
    can_resume = !ui_file_is_missing(RT_AUTOSAVE);
}

static void start_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, RT_TITLE, false);
    start_list.row_height = area.h / start_list.count;
    ui_list(area, &start_list);
}

static bool song_opened;

static void open_from_start(void)
{
    bool replaces = start_list.selected >= START_NEW &&
                    start_list.selected <= START_DEMOS;

    if (replaces && app_kept_is_unsaved() &&
        !app_confirm(ui_tr(ROCKTRACK_ASK_ANOTHER),
                     ui_tr(ROCKTRACK_CHANGES_LOST)))
        return;
    switch (start_list.selected) {
    case START_RESUME: song_opened = can_resume && app_resume(); break;
    case START_NEW: song_opened = app_new_song(); break;
    case START_OPEN: song_opened = app_open(); break;
    case START_DEMOS: song_opened = app_demos(); break;
    case START_SETUP: app_setup_menu(); break;
    case START_HELP: app_help(); break;
    case START_ABOUT: app_about(); break;
    }
}

/* The song is on the screen: the editor's first look at it */
static void start_editing(void)
{
    app_in_editor = true;
    if (app.view == VIEW_SONG)
        app.sline = MAX(app.sline, 0);
    notes_reset();
}

static bool start_event(const struct ui_event *event)
{
    static const struct ui_screen *const views[VIEW_COUNT] = {
        &notes_screen, &song_screen, &sound_screen,
    };

    if (event->type != UI_ACTIVATE)
        return ui_list_event(&start_list, event);
    start_list.selected = event->target - start_list.first_id;
    song_opened = false;
    touch_run_core(open_from_start);
    if (song_opened) {
        start_editing();
        ui_push(views[app.view]);
    }
    return true;
}

static const struct ui_screen start_screen = {
    .name = "start", .enter = start_enter, .draw = start_draw,
    .event = start_event,
};

/* ---- the app ---- */

void touch_close_song(void)
{
    eng_stop();
    app_state_save();
    app_in_editor = false;
}

static void leave(enum plugin_status status)
{
    (void)status;
    if (app_in_editor)
        touch_close_song();
}

enum plugin_status touch_run(bool song_is_open)
{
    const struct ui_app rocktrack = {
        .name = "rocktrack", .poll = poll, .leave = leave,
        .first = song_is_open ? &notes_screen : &start_screen,
        .uses_plugin_buffer = true, .texts = &rocktrack_texts,
    };

    ui_theme_load();
    draw_init(cfg.textsize);
    if (song_is_open)
        start_editing();
    return ui_run(&rocktrack);
}
