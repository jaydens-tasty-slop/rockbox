/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rhythms kept under a name. */
#include "beat.h"
#include "lang.h"
#include "plugintexts/beat.h"

enum { ID_SAVE = 1, ID_ROWS = 100 };

static void draw_preset(struct rect r, int index, bool focused);

static struct ui_list list = {
    .draw_row = draw_preset, .first_id = ID_ROWS,
};

static void draw_preset(struct rect r, int index, bool focused)
{
    const struct preset *preset = &settings.presets[index];
    char value[24];

    (void)focused;
    rb->snprintf(value, sizeof(value), "%d, %d/%d", preset->rhythm.tempo,
                 preset->rhythm.beats, preset->rhythm.unit);
    ui_list_row(r, UI_SMALL ? UI_ICON_NONE : UI_ICON_NOTE, preset->name,
                value);
}

static void draw_save_button(struct rect r)
{
    const char *shorter = ui_tr(BEAT_SAVE_RHYTHM_SHORT);
    const char *label = UI_SMALL ? shorter
        : ui_line_that_fits(r.w - 2 * ui_metrics.gap,
                            ui_tr(BEAT_SAVE_RHYTHM), shorter);

    ui_button(r, label, UI_PRIMARY, ID_SAVE);
}

static void presets_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(BEAT_PRESETS), false);
    if (ui_focus() != ID_SAVE || !ui_has_few_lines())
        ui_key_hint(&area, ui_focus() == ID_SAVE ? ui_tr(LANG_SAVE)
                    : ui_hint_that_fits(ui_tr(BEAT_HINT_USE),
                                        ui_tr(BEAT_HINT_USE_SHORT)),
                    NULL);
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);
    draw_save_button(ui_cut_buttons(&area));
    rect_cut_bottom(&area, ui_metrics.gap);

    list.count = settings.preset_count;
    if (list.count == 0)
        ui_message(area, UI_ICON_BOOKMARK, ui_tr(BEAT_NO_PRESETS),
                   ui_tr(BEAT_NO_PRESETS_HINT));
    else
        ui_list(area, &list);
}

/* ---- */

static void save_present(void)
{
    if (settings.preset_count == MAX_PRESETS) {
        ui_toast(ui_tr(BEAT_NO_ROOM));
        return;
    }
    struct preset *preset = &settings.presets[settings.preset_count];
    preset->rhythm = settings.rhythm;
    rb->snprintf(preset->name, sizeof(preset->name), "%s %d",
                 tempo_name(settings.rhythm.tempo),
                 settings.preset_count + 1);
    settings.preset_count++;
    ui_toast(ui_tr(BEAT_SAVED));
}

static void use(int index)
{
    settings.rhythm = settings.presets[index].rhythm;
    metronome_rhythm_changed();
    metronome_set_tempo(settings.rhythm.tempo);
    ui_pop();
}

static void rename_preset(struct preset *preset)
{
    char name[PRESET_NAME];

    rb->strlcpy(name, preset->name, sizeof(name));
    if (ui_edit_text(name, sizeof(name)) && name[0])
        rb->strlcpy(preset->name, name, sizeof(preset->name));
}

static void delete(int index)
{
    int after = settings.preset_count - index - 1;

    memmove(&settings.presets[index], &settings.presets[index + 1],
            after * sizeof(settings.presets[0]));
    settings.preset_count--;
    memset(&settings.presets[settings.preset_count], 0,
           sizeof(settings.presets[0]));
}

static void change(int index)
{
    static const ui_text_id choice_names[] = {
        LANG_RENAME, BEAT_REPLACE, LANG_DELETE,
    };
    const char *choices[ARRAYLEN(choice_names)];
    struct preset *preset = &settings.presets[index];

    ui_tr_all(choices, choice_names, ARRAYLEN(choice_names));
    switch (ui_choose(preset->name, choices, ARRAYLEN(choices), 0)) {
    case 0:
        rename_preset(preset);
        break;
    case 1:
        preset->rhythm = settings.rhythm;
        break;
    case 2:
        delete(index);
        break;
    default:
        break;
    }
    ui_redraw();
}

static bool presets_event(const struct ui_event *event)
{
    int index = event->target - ID_ROWS;
    bool on_row = index >= 0 && index < settings.preset_count;

    if (event->type == UI_ACTIVATE && event->target == ID_SAVE) {
        save_present();
        return true;
    }
    if (event->type == UI_ACTIVATE && on_row) {
        use(index);
        return true;
    }
    if (event->type == UI_ACTIVATE_LONG && on_row) {
        change(index);
        return true;
    }
    return ui_list_event(&list, event);
}

const struct ui_screen presets_screen = {
    .name = "presets", .enter = metronome_keep_light, .draw = presets_draw,
    .event = presets_event,
};
