/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What fills the card: by kind, music by format, and some counts. The
 * folders are in scr_folders.c. */
#include "pages.h"
#include "lang.h"

enum { ID_COUNT = 1, ID_ROWS = 10 };

/* The list under the bar: the kinds, then the ways to more */
enum more_row { ROW_FOLDERS, ROW_FORMATS, ROW_NUMBERS, ROW_AGAIN, MORE_ROWS };

/* ---- counting ---- */

static struct usage counting;           /* `saved` keeps the last whole one */

static void count_status(struct ui_job_status *status)
{
    struct card_space space = card_space();
    uint64_t used = space.total - space.free;

    status->count = counting.root.all.files;
    status->unit = ui_plural(PLAYERINFO_UNIT_FILES, status->count);
    status->place = usage_place();
    if (used > 0)
        status->permille = MIN(counting.root.all.bytes * 1000 / used, 1000);
}

static void count_finish(bool complete)
{
    usage_stop();
    if (!complete)
        return;
    saved.usage = counting;
    saved.usage_when = moment_now();
    saved.has_usage = true;
}

static void count_card(void)
{
    static struct ui_job job = {
        .step = usage_step, .status = count_status, .finish = count_finish,
    };

    job.title = ui_tr(PLAYERINFO_COUNTING);
    if (usage_start("/", &counting.root, &counting))
        ui_job_run(&job);
    else
        ui_toast(ui_tr(PLAYERINFO_NOT_READ));
}

/* ---- music by format ---- */

static int formats_in_use[FORMAT_COUNT], formats_shown;
static uint64_t largest_format;

static void format_row(struct rect r, int index, bool focused)
{
    int format = formats_in_use[index];
    const struct usage_amount *amount = &saved.usage.formats[format];
    char bytes[16], label[48];
    struct bar_row row = {
        .label = label, .value_text = bytes, .value = amount->bytes,
        .max = largest_format, .color = chart_color(KIND_MUSIC),
    };

    (void)focused;
    rb->snprintf(label, sizeof(label), "%s: %u", music_format_name(format),
                 (unsigned)amount->files);
    ui_format_bytes(bytes, sizeof(bytes), amount->bytes);
    draw_bar_row(r, &row);
}

static struct ui_list format_list = { .draw_row = format_row };

static void formats_enter(void)
{
    formats_shown = 0;
    largest_format = 0;
    for (int i = 0; i < FORMAT_COUNT; i++) {
        if (saved.usage.formats[i].files == 0)
            continue;
        formats_in_use[formats_shown++] = i;
        largest_format = MAX(largest_format, saved.usage.formats[i].bytes);
    }
    format_list.count = formats_shown;
    format_list.row_height = bar_row_height();
}

static void formats_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(UI_TIGHT_TOUCH ? PLAYERINFO_FORMATS
                                          : PLAYERINFO_BY_FORMAT), true);
    if (formats_shown == 0)
        ui_message(area, UI_ICON_NOTE, ui_tr(PLAYERINFO_NO_MUSIC),
                   ui_tr(PLAYERINFO_COPY_MUSIC));
    else
        ui_list(area, &format_list);
}

static bool formats_event(const struct ui_event *event)
{
    return menu_event(event) || ui_list_event(&format_list, event);
}

static const struct ui_screen formats_screen = {
    .name = "formats", .enter = formats_enter, .draw = formats_draw,
    .event = formats_event,
};

/* ---- counts ---- */

enum number {
    NUMBER_FILES, NUMBER_FOLDERS, NUMBER_MUSIC, NUMBER_PICTURES,
    NUMBER_VIDEOS, NUMBER_PLAYLISTS, NUMBER_MOST, NUMBER_NOT_COUNTED,
    NUMBER_COUNT
};

static const ui_text_id number_labels[NUMBER_COUNT] = {
    [NUMBER_FILES] = PLAYERINFO_FILES, [NUMBER_FOLDERS] = PLAYERINFO_FOLDERS,
    [NUMBER_MUSIC] = PLAYERINFO_MUSIC_FILES,
    [NUMBER_PICTURES] = PLAYERINFO_PICTURES,
    [NUMBER_VIDEOS] = PLAYERINFO_VIDEOS, [NUMBER_PLAYLISTS] = LANG_PLAYLISTS,
    [NUMBER_MOST] = PLAYERINFO_MOST_IN_FOLDER,
    [NUMBER_NOT_COUNTED] = PLAYERINFO_UNREADABLE,
};

static int number_value(enum number number)
{
    const struct usage *usage = &saved.usage;

    switch (number) {
    case NUMBER_FILES:       return usage->root.all.files;
    case NUMBER_FOLDERS:     return usage->folders;
    case NUMBER_MUSIC:       return usage->kinds[KIND_MUSIC].files;
    case NUMBER_PICTURES:    return usage->kinds[KIND_PICTURES].files;
    case NUMBER_VIDEOS:      return usage->videos;
    case NUMBER_PLAYLISTS:   return usage->playlists;
    case NUMBER_MOST:        return usage->most_files;
    default:                 return usage->not_counted;
    }
}

static void number_row(struct rect r, int index, bool focused)
{
    char text[12];

    (void)focused;
    rb->snprintf(text, sizeof(text), "%d", number_value(index));
    ui_list_row(r, UI_ICON_NONE, ui_tr(number_labels[index]), text);
}

static struct ui_list number_list = { .draw_row = number_row };

static void numbers_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(PLAYERINFO_COUNTS), true);
    /* the last row only when there is something to tell */
    number_list.count = saved.usage.not_counted ? NUMBER_COUNT
                                                : NUMBER_NOT_COUNTED;
    ui_list(area, &number_list);
}

static bool numbers_event(const struct ui_event *event)
{
    return menu_event(event) || ui_list_event(&number_list, event);
}

static const struct ui_screen numbers_screen = {
    .name = "counts", .draw = numbers_draw, .event = numbers_event,
};

/* ---- storage ---- */

static void draw_kind_row(struct rect r, enum usage_kind kind)
{
    char bytes[16];

    chart_swatch(rect_cut_left(&r, ui_metrics.icon), kind);
    rect_cut_left(&r, ui_metrics.gap);
    ui_list_row(r, UI_ICON_NONE, usage_kind_name(kind),
                ui_format_bytes(bytes, sizeof(bytes),
                                saved.usage.kinds[kind].bytes));
}

static void storage_row(struct rect r, int index, bool focused)
{
    static const struct { enum ui_icon icon; ui_text_id label; } more[] = {
        [ROW_FOLDERS] = { UI_ICON_FOLDER, PLAYERINFO_LARGEST },
        [ROW_FORMATS] = { UI_ICON_NOTE, PLAYERINFO_BY_FORMAT },
        [ROW_NUMBERS] = { UI_ICON_FILE, PLAYERINFO_COUNTS },
        [ROW_AGAIN]   = { UI_ICON_UNDO, PLAYERINFO_COUNT_AGAIN },
    };
    char when[24];
    int row = index - KIND_COUNT;

    (void)focused;
    if (row < 0) {
        draw_kind_row(r, index);
        return;
    }
    format_moment(when, sizeof(when), &saved.usage_when);
    ui_list_row(r, more[row].icon, ui_tr(more[row].label),
                row == ROW_AGAIN ? when : NULL);
}

static struct ui_list storage_list = {
    .count = KIND_COUNT + MORE_ROWS, .draw_row = storage_row,
    .first_id = ID_ROWS,
};

static void draw_free_space(struct rect r)
{
    struct card_space space = card_space();
    char digits[12], unit[24], text[32], total[16];
    uint64_t kinds[KIND_COUNT];

    struct rect bar = rect_cut_bottom(&r, UI_SMALL ? 7 : 14);
    for (int i = 0; i < KIND_COUNT; i++)
        kinds[i] = saved.has_usage ? saved.usage.kinds[i].bytes : 0;
    chart_parts(bar, kinds, KIND_COUNT, space.total);

    rect_cut_bottom(&r, ui_metrics.gap);
    rb->snprintf(unit, sizeof(unit), ui_tr(PLAYERINFO_UNIT_FREE),
                 ui_format_bytes_split(digits, sizeof(digits), space.free));
    rb->snprintf(text, sizeof(text), ui_tr(PLAYERINFO_OF_TOTAL),
                 ui_format_bytes(total, sizeof(total), space.total));
    /* the size of the card gives way when a large font leaves no room */
    if (ui_text_width(text) <= r.w / 2) {
        struct rect words = rect_cut_right(&r, ui_text_width(text));
        if (ui_is_crowded())        /* the value is no higher than a text */
            rect_cut_right(&r, ui_metrics.gap);
        else
            words = rect_cut_bottom(&words, ui_metrics.text);
        ui_text(words, text, ui_colors.text_dim, UI_RIGHT);
    }
    draw_value(r, digits, unit, ui_colors.text, UI_LEFT);
}

static void storage_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(PLAYERINFO_STORAGE), true);
    ui_key_hint_if_room(&area,
                        ui_tr(saved.has_usage ? UI_OPEN : PLAYERINFO_COUNT));
    rect_cut_top(&area, ui_metrics.gap / 2);
    draw_free_space(rect_cut_top(&area, ui_metrics.text * 2 +
                                        ui_metrics.gap * 2));
    rect_cut_top(&area, ui_metrics.gap);
    if (saved.has_usage) {
        ui_list(area, &storage_list);
        return;
    }
    ui_button(ui_cut_buttons(&area),
              ui_tr(PLAYERINFO_COUNT_FILES), UI_PRIMARY, ID_COUNT);
    ui_message(area, UI_ICON_FOLDER, ui_tr(PLAYERINFO_NOT_COUNTED),
               ui_tr(PLAYERINFO_SEE_CARD));
}

static void open_row(int row)
{
    char text[32];
    int files;

    switch (row) {
    case KIND_MUSIC:
    case KIND_COUNT + ROW_FORMATS:
        ui_push(&formats_screen);
        break;
    case KIND_COUNT + ROW_FOLDERS:
        folders_open();
        break;
    case KIND_COUNT + ROW_NUMBERS:
        ui_push(&numbers_screen);
        break;
    case KIND_COUNT + ROW_AGAIN:
        count_card();
        break;
    default:                            /* a kind with no page of its own */
        files = saved.usage.kinds[row].files;
        rb->snprintf(text, sizeof(text),
                     ui_plural(PLAYERINFO_FILE_COUNT, files), files);
        ui_toast(text);
        break;
    }
}

static bool storage_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        if (event->target == ID_COUNT)
            count_card();
        else
            open_row(event->target - ID_ROWS);
        return true;
    }
    return menu_event(event) ||
           (saved.has_usage && ui_list_event(&storage_list, event));
}

static const struct ui_screen storage_screen = {
    .name = "storage", .draw = storage_draw, .event = storage_event,
};

void storage_open(void)
{
    ui_push(&storage_screen);
    if (!saved.has_usage)
        count_card();
}
