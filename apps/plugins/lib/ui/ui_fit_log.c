/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Simulators only: which texts don't fit. With the file FIT_SWITCH on the
 * card, each is a line in the simulator's output, once a screen, for
 * tools/ui_fit_walk.py. */
#include "ui_internal.h"

#ifdef SIMULATOR
#define FIT_SWITCH "/.rockbox/log_text_fit"

/* The texts on the screen, less their fonts' empty rows */
static struct drawn { struct rect box; char text[40]; } drawn[96];
static int drawn_count;

static unsigned reported[128];
static int report_count;

static bool is_on(void)
{
    static int state;

    if (state == 0)
        state = rb->file_exists(FIT_SWITCH) ? 1 : -1;
    return state > 0;
}

static bool is_new(unsigned hash)
{
    for (int i = 0; i < MIN(report_count, (int)ARRAYLEN(reported)); i++)
        if (reported[i] == hash)
            return false;
    reported[report_count++ % ARRAYLEN(reported)] = hash;
    return true;
}

static unsigned hash_of(unsigned hash, const char *text)
{
    while (*text)
        hash = (hash ^ (unsigned char)*text++) * 16777619u;
    return hash;
}

/* `kind`: what happened to it */
static void report(const char *kind, const char *text, int width, int room)
{
    if (is_new(hash_of(hash_of(room, kind), text)))
        ui_log("fit %s %d/%d %s", kind, width, room, text);
}

static void find_overlaps(const struct drawn *new)
{
    for (int i = 0; i < drawn_count; i++) {
        struct rect both = rect_intersection(drawn[i].box, new->box);
        unsigned hash = hash_of(hash_of(0, drawn[i].text), new->text);

        if (both.w > 2 && both.h > 2 && is_new(hash))
            ui_log("fit overlap %d/%d %s | %s", both.w, both.h, drawn[i].text,
                   new->text);
    }
}

void ui_fit_screen(bool is_other)
{
    drawn_count = 0;
    if (is_other)
        report_count = 0;
}

void ui_fit_covered(struct rect r)
{
    int kept = 0;

    for (int i = 0; i < drawn_count; i++)
        if (rect_is_empty(rect_intersection(drawn[i].box, r)))
            drawn[kept++] = drawn[i];
    drawn_count = kept;
}

void ui_fit_line(struct rect r, const char *text, enum ui_align align)
{
    int width = ui_text_width(text), shown = MIN(width, r.w);
    int height = ui_metrics.text;
    struct drawn new;

    if (!is_on() || !text[0])
        return;
    if (width > r.w)
        report(ui_text_least_width(text) > r.w ? "cut" : "narrow", text,
               width, r.w);
    if (r.w <= 0 || !ui_visible(r))
        return;
    new.box = (struct rect){
        ui_aligned(r, shown, align),
        r.y + (r.h - height) / 2 + height / 8, shown, height * 3 / 4,
    };
    rb->strlcpy(new.text, text, sizeof(new.text));
    /* a list's rows may be: they scroll */
    if (ui_clip_get().h == LCD_HEIGHT &&
        (new.box.y < 0 || rect_bottom(new.box) > LCD_HEIGHT))
        report("outside", text, rect_bottom(new.box), LCD_HEIGHT);
    new.box = rect_intersection(new.box, ui_clip_get());
    find_overlaps(&new);
    if (drawn_count < (int)ARRAYLEN(drawn))
        drawn[drawn_count++] = new;
}

void ui_fit_lines_left(struct rect r, const char *text, const char *left)
{
    if (is_on() && *left && r.w > 0)
        report("lines", text, ui_text_wrapped_height(r.w, text), r.h);
}
#endif
