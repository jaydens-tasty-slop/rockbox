/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A file's MD5 checksum, and whether it is what a list beside it says. */
#include "properties.h"
#include "hash_list.h"
#include "work.h"

enum { ID_SAVE = 1 };

static char path[MAX_PATH], list[MAX_PATH];
static enum hash_state state;
static enum hash_known known;
static bool saved;
static struct rect progress;            /* the part that changes */

/* ---- drawing ---- */

static void draw_progress(struct rect r)
{
    char done[24], total[24], text[64];
    int permille = hash_bytes_total() > 0
                   ? (uint64_t)hash_bytes_done() * 1000 / hash_bytes_total()
                   : 0;

    ui_format(text, sizeof(text), ui_tr(FILES_OF),
              ui_format_bytes(done, sizeof(done), hash_bytes_done()),
              ui_format_bytes(total, sizeof(total), hash_bytes_total()));
    r = rect_centered(r, r.w, ui_metrics.text * 5 + ui_metrics.gap);
    draw_busy_strip(rect_cut_bottom(&r, busy_strip_height()), permille);
    rect_cut_bottom(&r, ui_metrics.gap);
    ui_text(rect_cut_bottom(&r, ui_metrics.text), text, ui_colors.text_dim,
            UI_LEFT);
    rb->snprintf(done, sizeof(done), "%d", permille / 10);
    draw_large_amount(r, done, "%");
}

static const struct { enum ui_icon icon; ui_text_id title; } verdicts[] = {
    [HASH_UNKNOWN] = { UI_ICON_FILE, FILES_CHECKSUM },
    [HASH_SAME] = { UI_ICON_CHECK, FILES_INTACT },
    [HASH_DIFFERENT] = { UI_ICON_CLOSE, FILES_FILE_DIFFERENT },
};

static ui_color verdict_color(void)
{
    return known == HASH_SAME ? ui_colors.positive
           : known == HASH_DIFFERENT ? ui_colors.negative
           : ui_colors.accent;
}

/* In four groups of eight, two in a line: to compare by eye */
static void draw_hash(struct rect r)
{
    const char *hash = hash_text();
    char line[2 * 8 + 3];

    for (int i = 0; i < 2; i++, hash += 16) {
        rb->snprintf(line, sizeof(line), "%.8s  %.8s", hash, hash + 8);
        if (UI_TIGHT && ui_text_width(line) > r.w)
            rb->snprintf(line, sizeof(line), "%.8s %.8s", hash, hash + 8);
        ui_text(rect_cut_top(&r, ui_metrics.text), line, ui_colors.text,
                UI_CENTER);
    }
}

static const char *explain(char *text, size_t size)
{
    if (known == HASH_UNKNOWN)
        return ui_tr(saved ? FILES_SAVED_BESIDE : FILES_NO_LIST_BESIDE);
    rb->snprintf(text, size,
                 ui_tr(known == HASH_SAME ? FILES_AS_IT_SAYS
                                          : FILES_SAYS_OTHERWISE),
                 path_name(list));
    return text;
}

static void draw_result(struct rect area)
{
    char text[MAX_PATH + 64];
    const char *explanation = explain(text, sizeof(text));
    int space = ui_metrics.gap;

    if (known == HASH_UNKNOWN && !saved) {
        ui_button(ui_cut_buttons(&area),
                  ui_tr(FILES_SAVE_IT),
                  UI_SECONDARY, ID_SAVE);
        rect_cut_bottom(&area, space);
    }
    if (known == HASH_UNKNOWN && !saved)
        explanation = ui_line_that_fits(2 * area.w, explanation,
                                        ui_tr(FILES_NO_LIST_SHORT));
    int disc = MIN(verdict_size(), area.h / 4);
    int words = wrapped_height(area.w, explanation, 3);
    area = rect_centered(area, area.w, MIN(area.h, disc + words + 3 * space +
                                           3 * ui_metrics.text));
    draw_verdict(rect_cut_top(&area, disc), verdicts[known].icon,
                 verdict_color());
    rect_cut_top(&area, space);
    ui_text(rect_cut_top(&area, ui_metrics.text), ui_tr(verdicts[known].title),
            ui_colors.text, UI_CENTER);
    rect_cut_top(&area, space);
    draw_hash(rect_cut_top(&area, 2 * ui_metrics.text));
    rect_cut_top(&area, space);
    ui_text_wrapped(area, explanation, ui_colors.text_dim, UI_CENTER);
}

static void checksum_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, path_name(path), true);
    if (state == HASH_DONE)
        draw_result(area);
    else if (state == HASH_FAILED)
        ui_message(area, UI_ICON_FILE, ui_tr(FILES_FILE_UNREADABLE), NULL);
    else {
        progress = area;
        draw_progress(progress);
    }
}

/* ---- the work ---- */

static bool step(void)
{
    state = hash_step();
    return state == HASH_RUNNING;
}

static void checksum_tick(void)
{
    if (!work_do_some(step)) {
        ui_set_tick_rate(0);
        if (state == HASH_DONE)
            known = hash_compare(path, hash_text(), list);
        if (state == HASH_DONE)
            ui_say(ui_tr(verdicts[known].title));
        ui_redraw();
    } else if (work_shows_now())
        ui_redraw_rect(progress);
}

static void checksum_enter(void)
{
    if (state == HASH_RUNNING)
        ui_set_tick_rate(WORK_TICKS_A_SECOND);
}

/* As song.mp3.md5, which md5sum on a computer can check */
static void save(void)
{
    rb->strcpy(list, path);
    if (rb->strlcat(list, ".md5", sizeof(list)) >= sizeof(list) ||
        rb->file_exists(list)) {
        ui_toast(ui_tr(FILES_NO_FREE_NAME));
        return;
    }
    int file = rb->open(list, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (file >= 0) {
        int length = rb->fdprintf(file, "%s  %s\n", hash_text(),
                                  path_name(path));
        saved = length > 0;
        rb->close(file);
    }
    if (!saved)
        ui_toast(ui_tr(FILES_CARD_NOT_WRITTEN));
}

static bool checksum_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        save();
        return true;
    }
    if (event->type == UI_KEY_BACK) {
        hash_stop();
        return false;                   /* and leave the screen */
    }
    return app_menu_event(event);
}

static const struct ui_screen checksum_screen = {
    .name = "checksum", .enter = checksum_enter, .draw = checksum_draw,
    .event = checksum_event, .tick = checksum_tick,
};

void checksum_show(const char *of)
{
    rb->strlcpy(path, of, sizeof(path));
    saved = false;
    known = HASH_UNKNOWN;
    state = hash_start(path) ? HASH_RUNNING : HASH_FAILED;
    ui_push(&checksum_screen);
}
