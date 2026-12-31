/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "label.h"

/* ---- the signs ---- */

static const struct ui_stroke times[] = {
    { 22, 22, 78, 78 }, { 78, 22, 22, 78 },
};
static const struct ui_stroke divide[] = {
    { 12, 50, 88, 50 }, { 50, 20, 50, 21 }, { 50, 79, 50, 80 },
};
static const struct ui_stroke minus[] = { { 14, 50, 86, 50 } };
static const struct ui_stroke plus[] = {
    { 14, 50, 86, 50 }, { 50, 14, 50, 86 },
};
static const struct ui_stroke equals[] = {
    { 14, 34, 86, 34 }, { 14, 66, 86, 66 },
};
static const struct ui_stroke root[] = {
    { 4, 58, 18, 52 }, { 18, 52, 36, 92 }, { 36, 92, 60, 10 },
    { 60, 10, 98, 10 },
};
static const struct ui_stroke cube_root[] = {
    { 18, 64, 28, 60 }, { 28, 60, 42, 94 }, { 42, 94, 62, 18 },
    { 62, 18, 98, 18 },
    { 4, 6, 26, 6 }, { 26, 6, 14, 22 }, { 14, 22, 26, 30 },
    { 26, 30, 20, 44 }, { 20, 44, 4, 42 },
};
static const struct ui_stroke pi[] = {
    { 8, 34, 92, 34 }, { 32, 34, 28, 72 }, { 28, 72, 18, 88 },
    { 66, 34, 66, 76 }, { 66, 76, 74, 88 }, { 74, 88, 86, 82 },
};
static const struct ui_stroke store[] = {
    { 8, 50, 92, 50 }, { 64, 24, 92, 50 }, { 92, 50, 64, 76 },
};
static const struct ui_stroke backspace[] = {
    { 4, 50, 32, 20 }, { 32, 20, 96, 20 }, { 96, 20, 96, 80 },
    { 96, 80, 32, 80 }, { 32, 80, 4, 50 },
    { 50, 38, 74, 62 }, { 74, 38, 50, 62 },
};
static const struct ui_stroke plus_minus[] = {
    { 50, 6, 50, 62 }, { 20, 34, 80, 34 }, { 20, 88, 80, 88 },
};
static const struct ui_stroke ohm[] = {
    { 10, 90, 36, 90 }, { 36, 90, 36, 78 }, { 36, 78, 18, 60 },
    { 18, 60, 14, 38 }, { 14, 38, 26, 18 }, { 26, 18, 50, 10 },
    { 50, 10, 74, 18 }, { 74, 18, 86, 38 }, { 86, 38, 82, 60 },
    { 82, 60, 64, 78 }, { 64, 78, 64, 90 }, { 64, 90, 90, 90 },
};

static const struct { const struct ui_stroke *strokes; int count; }
signs[LABEL_SIGNS] = {
    [1] = { times, ARRAYLEN(times) }, [2] = { divide, ARRAYLEN(divide) },
    [3] = { minus, ARRAYLEN(minus) }, [4] = { plus, ARRAYLEN(plus) },
    [5] = { equals, ARRAYLEN(equals) }, [6] = { root, ARRAYLEN(root) },
    [7] = { cube_root, ARRAYLEN(cube_root) }, [8] = { pi, ARRAYLEN(pi) },
    [9] = { store, ARRAYLEN(store) },
    [10] = { backspace, ARRAYLEN(backspace) },
    [11] = { plus_minus, ARRAYLEN(plus_minus) }, [12] = { ohm, ARRAYLEN(ohm) },
};

/* ---- for speech ---- */

#if UI_SPEECH
static const char *raised_words(const char *raised)
{
    return *raised == '2' ? "\xc2\xb2" : *raised == '3' ? "\xc2\xb3" : "^";
}

void label_add_words(char *text, size_t size, const char *label)
{
    static const char *const words[LABEL_SIGNS] = {
        [1] = "\xc3\x97", [2] = "\xc3\xb7", [3] = "\xe2\x88\x92",
        [4] = "+", [5] = "=", [6] = "\xe2\x88\x9a",
        [7] = "cube \xe2\x88\x9a", [8] = "\xcf\x80", [9] = " store ",
        [10] = "Delete", [11] = "\xc2\xb1", [12] = "\xce\xa9",
    };
    bool raised = false;

    for (; *label; label++) {
        char itself[2] = { *label, '\0' };

        if (*label == LABEL_RAISE[0]) {
            raised = !raised;
            if (!raised)
                continue;
            rb->strlcat(text, raised_words(label + 1), size);
            if (label[1] == '2' || label[1] == '3')
                label++;
        } else
            rb->strlcat(text, *label > 0 && *label < LABEL_SIGNS
                              ? words[(int)*label] : itself, size);
    }
}

#endif /* UI_SPEECH */

static void say_label(struct rect r, const char *label)
{
    char text[64] = "";

    label_add_words(text, sizeof(text), label);
    ui_spoken(r, text);
}

/* ---- one sign ---- */

void label_draw_sign(struct rect r, char sign, int size, int thickness,
                     ui_color color)
{
    if (ui_is_read()) {
        say_label(r, (char[]){ sign, '\0' });
        return;
    }
    ui_strokes(rect_centered(r, size, size), signs[(int)sign].strokes,
               signs[(int)sign].count, thickness, color);
}

/* ---- labels, a run at a time ---- */

#define RUN_TEXT 64     /* Arabic is joined only within a run */

/* Part of a label that is all text or one sign */
struct run {
    char text[RUN_TEXT];
    bool is_sign, raised;
    int width;
};

static bool is_sign(char c)
{
    return c > 0 && c < LABEL_SIGNS;
}

/* The label is in the small font of the system */
static bool is_small;

static int sign_size(void)
{
    return is_small ? 7 : ui_metrics.text * 5 / 8;
}

static int run_text_width(const char *text)
{
    int width, height;

    if (!is_small)
        return ui_text_width(text);
    rb->font_getstringsize(text, &width, &height, FONT_SYSFIXED);
    return width;
}

/* ui_text() places a line by the height of the user's font */
static void draw_small_text(struct rect r, const char *text, ui_color color)
{
    int width, height;

    rb->font_getstringsize(text, &width, &height, FONT_SYSFIXED);
    r = (struct rect){ r.x, rect_mid_y(r) - height / 2,
                       ui_text_width(text), ui_metrics.text };
    rb->lcd_setfont(FONT_SYSFIXED);
    ui_text(r, text, color, UI_LEFT);
    rb->lcd_setfont(FONT_UI);
}

/* A letter of more than one byte isn't split between two runs */
static bool run_is_full(unsigned length, char next)
{
    bool in_letter = (next & 0xc0) == 0x80;

    return length >= RUN_TEXT - (in_letter ? 1 : 4);
}

/* The run at *label, which moves on to the next. `raised` lives through the
 * label. false: the label is at its end. */
static bool next_run(const char **label, bool *raised, struct run *run)
{
    unsigned length = 0;

    if (**label == LABEL_RAISE[0]) {
        *raised = !*raised;
        (*label)++;
    }
    if (**label == '\0')
        return false;

    run->raised = *raised;
    run->is_sign = is_sign(**label);
    do {
        run->text[length++] = *(*label)++;
    } while (!run->is_sign && **label && !is_sign(**label) &&
             **label != LABEL_RAISE[0] && !run_is_full(length, **label));
    run->text[length] = '\0';
    run->width = run->is_sign ? sign_size() + 2 : run_text_width(run->text);
    return true;
}

int label_width(const char *label)
{
    struct run run;
    bool raised = false;
    int width = 0;

    while (next_run(&label, &raised, &run))
        width += run.width;
    return width;
}

void label_draw(struct rect r, const char *label, ui_color color,
                enum ui_align align)
{
    struct run run;
    bool raised = false;
    int width = label_width(label);

    if (ui_is_read()) {
        say_label(r, label);
        return;
    }
    r.x = ui_aligned(r, width, align);

    while (next_run(&label, &raised, &run)) {
        struct rect place = r;

        place.w = run.width;
        if (run.raised)
            place.y -= is_small ? 2 : ui_metrics.text / 4;
        if (run.is_sign)
            label_draw_sign(place, run.text[0], sign_size(), 1, color);
        else if (is_small)
            draw_small_text(place, run.text, color);
        else
            ui_text(place, run.text, color, UI_LEFT);
        r.x += run.width;
    }
}

void label_draw_small(struct rect r, const char *label, ui_color color)
{
    is_small = true;
    label_draw(r, label, color, UI_CENTER);
    is_small = false;
}

void label_draw_tight(struct rect r, const char *text, ui_color color)
{
    int length = rb->strlen(text);
    char letter[2] = "";

    if (ui_is_read()) {
        ui_spoken(r, text);
        return;
    }
    r.x += (r.w - (ui_text_width(text) - (length - 1))) / 2;
    for (; *text; text++) {
        letter[0] = *text;
        r.w = ui_text_width(letter);
        ui_text(r, letter, color, UI_LEFT);
        r.x += r.w - 1;
    }
}
