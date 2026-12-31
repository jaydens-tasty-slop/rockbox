/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Tidy up: choose what counts as junk, look for it, see what was found, and
 * only then delete. junk_delete.c does the deleting. */
#include "pages.h"
#include "junk_delete.h"
#include "junk_find.h"
#include "junk_list.h"
#include "lib/folder_walk.h"

enum { ID_LOOK = 1, ID_CHOOSE, ID_DELETE, ID_DONE, ID_ROWS = 10 };

/* ---- deleting ---- */

static struct junk_delete current;
static int next_item;
static struct { bool shown, stopped; int files, failed; uint64_t bytes; } done;

/* Start on the next chosen item; false: there is none */
static bool start_next_item(void)
{
    while (next_item < junk_item_count()) {
        const struct junk_item *item = junk_item(next_item++);

        if (item->chosen) {
            junk_delete_start(&current, junk_path(item), item->is_folder,
                              item->bytes);
            return true;
        }
    }
    return false;
}

static void add_up(void)
{
    done.files += current.files;
    done.bytes += current.bytes;
    done.failed += current.failed;
    rb->memset(&current, 0, sizeof(current));
}

static bool delete_step(void)
{
    if (current.path[0] && junk_delete_step(&current))
        return true;
    add_up();
    return start_next_item();
}

static void delete_status(struct ui_job_status *status)
{
    status->permille = next_item * 1000 / MAX(junk_item_count(), 1);
    status->count = done.files + current.files;
    status->unit = ui_plural(PLAYERINFO_UNIT_DELETED, status->count);
    status->place = current.path;
}

static void delete_finish(bool complete)
{
    add_up();
    done.shown = true;
    done.stopped = !complete;
    junk_forget();
    saved.has_tidied = true;
    saved.tidied_when = moment_now();
    saved.tidied_files = done.files;
    saved.tidied_bytes = done.bytes;
    /* the count of what is on the card is no longer true */
    if (done.files > 0)
        saved.has_usage = false;
}

static void ask_and_delete(void)
{
    static struct ui_job job = {
        .step = delete_step, .status = delete_status, .finish = delete_finish,
    };
    struct junk_total total = junk_chosen_total();
    char count[12], bytes[16], question[128];

    if (total.items == 0) {
        ui_toast(ui_tr(PLAYERINFO_NOTHING_CHOSEN));
        return;
    }
    job.title = ui_tr(PLAYERINFO_DELETING);
    rb->snprintf(count, sizeof(count), "%d", total.files);
    ui_format(question, sizeof(question),
              ui_plural(PLAYERINFO_DELETE_ASK, total.files), count,
              ui_format_bytes(bytes, sizeof(bytes), total.bytes));
    if (!ui_confirm(question))
        return;
    rb->memset(&done, 0, sizeof(done));
    rb->memset(&current, 0, sizeof(current));
    next_item = 0;
    ui_job_run(&job);
}

/* ---- what was found ---- */

static bool stopped_looking;

/* "3.7 MB, 2 files, Music/Mira Vale": size, a folder's files, where it is */
static void describe_item(const struct junk_item *item, char *text,
                          size_t size)
{
    const char *path = junk_path(item) + 1;
    int place_length = path_name(path) - path;
    static char place[MAX_PATH];
    char bytes[16], files[32], amount[64];

    ui_format_bytes(bytes, sizeof(bytes), item->bytes);
    if (item->is_folder) {
        rb->snprintf(files, sizeof(files),
                     ui_plural(PLAYERINFO_FILE_COUNT, item->files),
                     item->files);
        ui_format(amount, sizeof(amount), ui_tr(PLAYERINFO_LIST), bytes,
                  files);
    } else
        rb->strlcpy(amount, bytes, sizeof(amount));

    if (place_length == 0) {
        rb->strlcpy(text, amount, size);
        return;
    }
    rb->snprintf(place, sizeof(place), "%.*s", MAX(place_length - 1, 0), path);
    ui_format(text, size, ui_tr(PLAYERINFO_LIST), amount, place);
}

static void found_row(struct rect r, int index, bool focused)
{
    const struct junk_item *item = junk_item(index);
    static char text[MAX_PATH + 64];

    (void)focused;
    struct rect toggle = rect_cut_right(&r, UI_SMALL ? 18 : 42);
    ui_toggle(toggle, item->chosen);
    rect_cut_right(&r, ui_metrics.gap);

    r = rect_centered(r, r.w, 2 * ui_metrics.text);
    rb->snprintf(text, sizeof(text), "%s%s", path_name(junk_path(item)),
                 item->is_folder ? "/" : "");
    ui_text(rect_cut_top(&r, ui_metrics.text), text,
            item->chosen ? ui_colors.text : ui_colors.text_dim, UI_LEFT);
    describe_item(item, text, sizeof(text));
    ui_text(r, text, ui_colors.text_dim, UI_LEFT);
}

static struct ui_list found_list = {
    .draw_row = found_row, .first_id = ID_ROWS,
};

static void draw_done(struct rect area)
{
    char title[80], detail[160], bytes[16];
    int deleted = done.stopped ? PLAYERINFO_STOPPED_DELETED
                               : PLAYERINFO_DELETED;

    ui_button(ui_cut_buttons(&area), ui_tr(UI_DONE),
              UI_PRIMARY, ID_DONE);
    rb->snprintf(title, sizeof(title), ui_plural(deleted, done.files),
                 done.files);
    if (done.failed)
        rb->snprintf(detail, sizeof(detail),
                     ui_plural(PLAYERINFO_NOT_DELETED, done.failed),
                     done.failed);
    else
        rb->snprintf(detail, sizeof(detail), ui_tr(PLAYERINFO_MORE_ROOM),
                     ui_format_bytes(bytes, sizeof(bytes), done.bytes));
    ui_message(area, done.failed ? UI_ICON_CLOSE : UI_ICON_CHECK, title,
               detail);
}

static void describe_chosen(char *text, size_t size)
{
    struct junk_total total = junk_chosen_total();
    char chosen[12], found[12];
    int format = junk_find_was_cut_short() ? PLAYERINFO_CHOSEN_MORE
                 : stopped_looking ? PLAYERINFO_CHOSEN_STOPPED
                 : PLAYERINFO_CHOSEN;

    rb->snprintf(chosen, sizeof(chosen), "%d", total.items);
    rb->snprintf(found, sizeof(found), "%d", junk_item_count());
    ui_format(text, size, ui_tr(format), chosen, found);
}

static void draw_found(struct rect area)
{
    struct junk_total total = junk_chosen_total();
    char bytes[16], text[96];

    rb->snprintf(text, sizeof(text), ui_tr(PLAYERINFO_DELETE_SIZE),
                 ui_format_bytes(bytes, sizeof(bytes), total.bytes));
    ui_button(rect_cut_top(&area, ui_metrics.button), text, UI_NEGATIVE,
              ID_DELETE);
    describe_chosen(text, sizeof(text));
    ui_text(rect_cut_top(&area, ui_metrics.text + ui_metrics.gap), text,
            ui_colors.text_dim, UI_LEFT);
    found_list.count = junk_item_count();
    found_list.row_height = fact_row_height();
    ui_list(area, &found_list);
}

static void found_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(PLAYERINFO_FOUND), true);
    if (done.shown) {
        ui_key_hint_if_room(&area, ui_tr(UI_DONE));
        draw_done(area);
    } else if (junk_item_count() > 0) {
        ui_key_hint_if_room(&area, ui_tr(PLAYERINFO_CHOOSE));
        draw_found(area);
    } else if (stopped_looking)
        ui_message(area, UI_ICON_SEARCH, ui_tr(PLAYERINFO_NOTHING_FOUND),
                   ui_tr(PLAYERINFO_STOPPED_EARLY));
    else
        ui_message(area, UI_ICON_CHECK, ui_tr(PLAYERINFO_NO_JUNK),
                   ui_tr(PLAYERINFO_NOTHING_TO_TIDY));
}

static bool found_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        if (event->target == ID_DONE)
            ui_pop();
        else if (event->target == ID_DELETE)
            ask_and_delete();
        else {
            struct junk_item *item = junk_item(event->target - ID_ROWS);
            item->chosen = !item->chosen;
        }
        return true;
    }
    return menu_event(event) ||
           (junk_item_count() > 0 && ui_list_event(&found_list, event));
}

/* The focus starts on the list, not on Delete */
static void found_enter(void)
{
    ui_set_focus(ID_ROWS);
}

static const struct ui_screen found_screen = {
    .name = "found", .enter = found_enter, .draw = found_draw,
    .event = found_event,
};

/* ---- looking ---- */

static void look_status(struct ui_job_status *status)
{
    status->count = junk_item_count();
    status->unit = ui_plural(PLAYERINFO_UNIT_FOUND, status->count);
    status->place = junk_find_place();
}

/* What was found before a stop is good to show too */
static void look_finish(bool complete)
{
    junk_find_stop();
    stopped_looking = !complete;
}

static void look_for_junk(void)
{
    static struct ui_job job = {
        .step = junk_find_step, .status = look_status, .finish = look_finish,
    };

    job.title = ui_tr(PLAYERINFO_LOOKING);
    done.shown = false;
    found_list.selected = 0;
    found_list.area.h = 0;              /* from the top */
    if (!junk_find_start()) {
        ui_toast(ui_tr(PLAYERINFO_NO_MEMORY));
        return;
    }
    ui_push(&found_screen);
    ui_job_run(&job);
}

/* ---- what to look for ---- */

static void type_row(struct rect r, int index, bool focused)
{
    const struct junk_type *type = &junk_types[index];
    char name[sizeof(type->pattern) + 1];

    (void)focused;
    ui_toggle(rect_cut_right(&r, UI_SMALL ? 18 : 42),
              junk_list_is_wanted(index));
    rect_cut_right(&r, ui_metrics.gap);
    if (type->is_group) {
        ui_text(r, type->pattern, ui_colors.text, UI_LEFT);
        return;
    }
    rb->snprintf(name, sizeof(name), "%s%s", type->pattern,
                 type->is_folder ? "/" : "");
    rect_cut_left(&r, 2 * ui_metrics.gap);
    ui_text(r, name, ui_colors.text_dim, UI_LEFT);
}

static struct ui_list type_list = {
    .draw_row = type_row, .first_id = ID_ROWS,
};

static void types_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(UI_TIGHT_TOUCH ? PLAYERINFO_KINDS_OF_JUNK
                                          : PLAYERINFO_WHAT_TO_LOOK_FOR),
              true);
    ui_key_hint_if_room(&area, ui_tr(PLAYERINFO_ON_OR_OFF));
    type_list.count = junk_type_count;
    ui_list(area, &type_list);
}

static bool types_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        junk_list_toggle(event->target - ID_ROWS);
        return true;
    }
    return menu_event(event) || ui_list_event(&type_list, event);
}

static const struct ui_screen types_screen = {
    .name = "junk types", .draw = types_draw, .event = types_event,
};

/* ---- the first screen ---- */

static void draw_last_time(struct rect r)
{
    char title[64], detail[96], when[24], bytes[16], count[12];

    if (!saved.has_tidied) {
        ui_message(r, UI_ICON_TRASH, ui_tr(PLAYERINFO_LEFT_BEHIND),
                   ui_tr(UI_SMALL || ui_is_crowded()
                         ? PLAYERINFO_ASKS_FIRST : PLAYERINFO_SEE_FIRST));
        return;
    }
    format_moment(when, sizeof(when), &saved.tidied_when);
    if (when[0])
        rb->snprintf(title, sizeof(title), ui_tr(PLAYERINFO_LAST_TIME_ON),
                     when);
    else
        rb->strlcpy(title, ui_tr(PLAYERINFO_LAST_TIME), sizeof(title));
    rb->snprintf(count, sizeof(count), "%d", saved.tidied_files);
    ui_format(detail, sizeof(detail),
              ui_plural(PLAYERINFO_DELETED_SIZE, saved.tidied_files), count,
              ui_format_bytes(bytes, sizeof(bytes), saved.tidied_bytes));
    ui_message(r, UI_ICON_TRASH, title, detail);
}

static const char *tidy_hint(void)
{
    if (junk_type_count == 0)
        return ui_tr(PLAYERINFO_HOLD_MENU);     /* nothing to choose */
    return ui_tr(ui_focus() == ID_LOOK ? PLAYERINFO_LOOK : PLAYERINFO_CHOOSE);
}

static void tidy_draw(void)
{
    struct rect area = ui_screen_area();
    int wanted = junk_list_count(true);
    char text[64], kinds[12], all[12];

    ui_header(&area, ui_tr(PLAYERINFO_TIDY_UP), true);
    ui_key_hint_if_room(&area, tidy_hint());
    if (junk_type_count == 0) {
        ui_message(area, UI_ICON_FILE, ui_tr(PLAYERINFO_LIST_MISSING),
                   ui_has_few_lines() && !ui_is_read()
                       ? "disktidy.config" : ui_tr(PLAYERINFO_COPY_LIST));
        return;
    }
    rect_cut_bottom(&area, UI_SMALL ? ui_metrics.gap : 0);
    if (wanted > 0) {
        ui_button(ui_cut_buttons(&area),
                  ui_tr(PLAYERINFO_LOOK_FOR_JUNK), UI_PRIMARY, ID_LOOK);
        rect_cut_bottom(&area, ui_metrics.gap);
        rb->snprintf(kinds, sizeof(kinds), "%d", wanted);
        rb->snprintf(all, sizeof(all), "%d", junk_list_count(false));
        ui_format(text, sizeof(text), ui_tr(PLAYERINFO_KINDS_CHOSEN), kinds,
                  all);
        ui_button(ui_cut_buttons(&area), text,
                  UI_SECONDARY, ID_CHOOSE);
    } else
        ui_button(ui_cut_buttons(&area),
                  ui_tr(PLAYERINFO_CHOOSE_KINDS), UI_PRIMARY, ID_CHOOSE);
    draw_last_time(area);
}

static bool tidy_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return menu_event(event);
    if (event->target == ID_LOOK)
        look_for_junk();
    else
        ui_push(&types_screen);
    return true;
}

static const struct ui_screen tidy_screen = {
    .name = "tidy", .enter = junk_list_save, .draw = tidy_draw,
    .event = tidy_event,
};

void tidy_open(void)
{
    if (junk_type_count == 0)
        junk_list_load();
    ui_push(&tidy_screen);
}
