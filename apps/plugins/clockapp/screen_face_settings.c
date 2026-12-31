/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The settings of the clock faces, as a list with their values. */
#include "clock.h"
#include "faces.h"
#include "state.h"

enum { ID_ROWS = 1 };

static const ui_text_id no_yes[] = { LANG_SET_BOOL_NO, LANG_SET_BOOL_YES };
static const ui_text_id date_formats[] = {
    [DATE_NONE] = CLOCK_NO_DATE, [DATE_US] = CLOCK_DATE_US,
    [DATE_EUROPEAN] = CLOCK_DATE_EUROPEAN,
    [DATE_JAPANESE] = CLOCK_DATE_JAPANESE,
};
static const ui_text_id backlights[] = {
    [BACKLIGHT_OFF] = CLOCK_ALWAYS_OFF,
    [BACKLIGHT_SYSTEM] = CLOCK_SYSTEM_SETTING,
    [BACKLIGHT_ON] = LANG_ALWAYS_ON,
};

#define MOST_OPTIONS 4

static const struct setting {
    ui_text_id name;
    uint8_t *value;
    const ui_text_id *options;
    int count;                  /* 2 change at once; more are a choice */
} settings[] = {
    { CLOCK_DATE_FORMAT, &state.face.date_format, date_formats, 4 },
    { CLOCK_SECONDS, &state.face.show_seconds, no_yes, 2 },
    { CLOCK_BLINKING_COLON, &state.face.blink_colon, no_yes, 2 },
    { CLOCK_DIAL_DATE, &state.face.dial_date, no_yes, 2 },
    { CLOCK_DIAL_SECONDS, &state.face.dial_seconds, no_yes, 2 },
    { CLOCK_DIAL_BORDER, &state.face.dial_border, no_yes, 2 },
    { CLOCK_BACKLIGHT, &state.face.backlight, backlights, 3 },
    { CLOCK_IDLE_POWER_OFF, &state.face.idle_power_off, no_yes, 2 },
};

enum {
    ROW_LOOK,
    ROW_SETTINGS,
    ROW_RESET = ROW_SETTINGS + ARRAYLEN(settings),
    ROW_COUNT
};

static void draw_row(struct rect r, int row, bool focused)
{
    (void)focused;
    if (row == ROW_LOOK)
        ui_list_row(r, UI_ICON_NONE, ui_tr(CLOCK_LOOK),
                    ui_tr(faces[face_chosen()].name));
    else if (row == ROW_RESET)
        ui_text(r, ui_tr(ui_has_large_font() && !ui_is_read()
                             ? CLOCK_RESET_FACE_SHORT : CLOCK_RESET_FACE),
                ui_colors.negative, UI_LEFT);
    else {
        const struct setting *setting = &settings[row - ROW_SETTINGS];
        ui_list_row(r, UI_ICON_NONE, ui_tr(setting->name),
                    ui_tr(setting->options[*setting->value % setting->count]));
    }
}

static struct ui_list list = {
    .count = ROW_COUNT, .first_id = ID_ROWS, .draw_row = draw_row,
};

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(CLOCK_FACE), true);
    ui_key_hint(&area, ui_tr(UI_CHANGE), NULL);
    ui_list(area, &list);
}

static void choose_look(void)
{
    const char *names[FACE_COUNT];

    for (int i = 0; i < FACE_COUNT; i++)
        names[i] = ui_tr(faces[i].name);
    int chosen = ui_choose(ui_tr(CLOCK_LOOK), names, FACE_COUNT,
                           face_chosen());
    if (chosen >= 0)
        face_choose(chosen);
}

static int choose_option(const struct setting *setting)
{
    const char *options[MOST_OPTIONS];

    ui_tr_all(options, setting->options, setting->count);
    return ui_choose(ui_tr(setting->name), options, setting->count,
                     *setting->value);
}

static void change(const struct setting *setting)
{
    int value = setting->count == 2 ? !*setting->value
                                    : choose_option(setting);

    if (value >= 0)
        *setting->value = value;
}

static void use_row(int row)
{
    if (row == ROW_LOOK)
        choose_look();
    else if (row == ROW_RESET) {
        if (ui_confirm(ui_tr(CLOCK_RESET_FACE_ASK)))
            state_reset_face();
    } else
        change(&settings[row - ROW_SETTINGS]);
    clock_set_backlight();
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event))
        return true;
    switch (event->type) {
    case UI_ACTIVATE:
        use_row(event->target - ID_ROWS);
        return true;
    case UI_KEY_MENU:
        clock_menu(CLOCK_FACE, NULL, 0);
        return true;
    case UI_KEY_BACK:
        state_save();
        return false;
    default:
        return false;
    }
}

void face_settings_open(void)
{
    static const struct ui_screen face_settings_screen = {
        .name = "face-settings", .draw = draw, .event = event,
    };

    ui_push(&face_settings_screen);
}
