/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "keypad.h"
#include "label.h"

static int key_gap(void)
{
    return UI_SMALL ? 2 : 5;
}

/* ---- where the keys are ---- */

static struct rect key_rect(struct rect r, const struct keypad *keypad,
                            int index)
{
    int column = index % keypad->columns, row = index / keypad->columns;
    int rows = keypad->rows;

    if (keypad->low_first_row) {
        int height = (r.h - key_gap() * (rows - 1)) * 2 / (3 * rows - 1);
        /* corners and a large font leave less room, but it has labels */
        if (ui_corner_rows() || (ui_has_large_font() && !UI_SMALL))
            height = MAX(height, ui_metrics.text + 4);
        struct rect first = rect_cut_top(&r, height);
        rect_cut_top(&r, key_gap());
        if (row == 0)
            return rect_column(first, column, keypad->columns, key_gap());
        row--;
        rows--;
    }
    return rect_cell(r, column, keypad->columns, row, rows, key_gap());
}

/* ---- how they look ---- */

struct key_look { ui_color surface, label; };

static ui_color operator_surface(void)
{
    return ui_mix(ui_colors.surface, ui_colors.accent, 22);
}

static ui_color clear_surface(void)
{
    return ui_mix(ui_colors.surface, ui_colors.negative, 14);
}

void keypad_use_colors(void)
{
    const ui_color colors[] = { operator_surface(), clear_surface() };

    ui_use_colors(colors, ARRAYLEN(colors));
}

static struct key_look key_look(enum key_role role, bool on)
{
    struct key_look look = { ui_colors.surface, ui_colors.text };

    switch (role) {
    case ROLE_DIGIT:
        look.surface = ui_colors.surface_high;
        break;
    case ROLE_OPERATOR:
        look.surface = on ? ui_colors.accent : operator_surface();
        look.label = on ? ui_colors.on_accent : ui_colors.accent;
        break;
    case ROLE_CLEAR:
        look.surface = clear_surface();
        look.label = ui_colors.negative;
        break;
    case ROLE_EQUALS:
        look.surface = ui_colors.accent;
        look.label = ui_colors.on_accent;
        break;
    case ROLE_MEMORY:
        look.surface = ui_colors.background;
        look.label = on ? ui_colors.accent : ui_colors.text_dim;
        break;
    default:
        if (on)
            look = (struct key_look){ ui_colors.text, ui_colors.background };
        break;
    }
    return look;
}

static void draw_focus_ring(struct rect r, int radius)
{
    int thickness = UI_SMALL ? 1 : 2;

    ui_outline_round(r, radius, thickness + 1, ui_colors.background);
    ui_outline_round(rect_inset(r, -1, -1), radius + 1, thickness + 1,
                     ui_colors.text);
}

/* A sign with small detail needs thin lines on a small key */
static bool is_detailed(char sign)
{
    return sign >= SIGN_ROOT[0];
}

static bool is_plain(const char *label)
{
    for (; *label; label++)
        if ((unsigned char)*label < ' ')
            return false;
    return true;
}

/* Below this height drawn digits are blots, and the font's are better */
#define SMALLEST_DIGITS 9

/* Letters closer together, or narrower where the library does that */
static void draw_long_label(struct rect r, const char *label, ui_color color)
{
    if (ui_is_short_of_room())
        ui_text(r, label, color, UI_CENTER);
    else
        label_draw_tight(r, label, color);
}

/* The user's font would run from key to key */
static bool is_far_too_low(struct rect r)
{
    return ui_has_few_lines() && r.h < ui_metrics.text - 4;
}

/* As high as the digits beside it, where the font is much larger than they */
static void draw_clear(struct rect r, int size, ui_color color)
{
    ui_arc(rect_mid_x(r), rect_mid_y(r), (size + 1) / 2, 2, 135, 405, color);
}

/* Digits are larger than the font where there is room, and a sign alone is
 * drawn as large. A comma isn't: drawn, it is hard to tell from the point.
 * Only a large font's hangs out of its key. */
static void draw_key_label(struct rect r, const char *label, ui_color color)
{
    int size = MIN(r.h * 11 / 20, UI_SMALL ? 10 : 19);
    bool alone = label[0] && !label[1];

    if (alone && label[0] < LABEL_SIGNS)
        label_draw_sign(r, label[0], size + 1,
                        UI_SMALL && is_detailed(label[0]) ? 1 : 2, color);
    else if (alone && size >= SMALLEST_DIGITS &&
             (rb->strchr(UI_SMALL ? "0123456789." : "0123456789.%", label[0]) ||
              (label[0] == ',' && ui_has_large_font())))
        ui_digits(rect_centered(r, r.w, size), label, color, UI_CENTER);
    else if (alone && label[0] == 'C' && ui_has_large_font() && !UI_SMALL &&
             !ui_is_read())
        draw_clear(r, size, color);
    else if (is_far_too_low(r))
        label_draw_small(r, label, color);
    else if (is_plain(label) && ui_text_width(label) > r.w - 4)
        draw_long_label(r, label, color);
    else
        label_draw(r, label, color, UI_CENTER);
}

static void draw_key(struct rect r, const struct keypad *keypad, int index)
{
    const struct key *key = &keypad->keys[index];
    int id = keypad->first_id + index;
    int radius = MIN(r.h / 3, ui_metrics.radius);
    bool on = keypad->is_on && keypad->is_on(key->code);
    struct key_look look = key_look(key->role, on);

    if (keypad->is_off && keypad->is_off(key->code)) {
        look.surface = ui_colors.surface;
        look.label = ui_colors.outline;
    }
    ui_target(r, id);
    if (!ui_visible(rect_inset(r, -2, -2)))
        return;
    if (ui_is_pressed(id))
        look.surface = ui_mix(look.surface, ui_colors.text, 35);
    if (look.surface != ui_colors.background)
        ui_fill_round(r, radius, look.surface);
    if (ui_is_focused(id))
        draw_focus_ring(r, radius);
    draw_key_label(r, keypad->label(key->code), look.label);
    if (on)
        ui_spoken_state(r, true);
}

void keypad_draw(struct rect r, const struct keypad *keypad)
{
    bool mirrored = ui_mirror_pause();

    for (int i = 0; i < keypad->columns * keypad->rows; i++)
        draw_key(key_rect(r, keypad, i), keypad, i);
    ui_mirror_resume(mirrored);
}

int keypad_code(const struct keypad *keypad, int target)
{
    int index = target - keypad->first_id;

    if (index < 0 || index >= keypad->columns * keypad->rows)
        return 0;
    return keypad->keys[index].code;
}

#if UI_SPEECH
static const char *key_words(const struct keypad *keypad, int code)
{
    static char words[24];

    words[0] = '\0';
    label_add_words(words, sizeof(words), keypad->label(code));
    return words;
}

void keypad_say(const struct keypad *keypad, int code)
{
    ui_say(key_words(keypad, code));
}
#endif

int keypad_target(const struct keypad *keypad, int code)
{
    for (int i = 0; i < keypad->columns * keypad->rows; i++)
        if (keypad->keys[i].code == code)
            return keypad->first_id + i;
    return 0;
}
