/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Every widget of the plugin UI library on a few screens: the library's test
 * and an example of an app written with it. Simulators only. */
#include "plugin.h"
#include "lib/ui/ui.h"

enum {
    ID_COUNT_UP = 1, ID_RESET, ID_DELETE,
    ID_VOLUME, ID_HOURS, ID_MINUTES,
    ID_PREVIOUS, ID_NEXT, ID_AWAKE,
    ID_CONFIRM, ID_CHOOSE, ID_WRITE,
    ID_SEGMENTS = 20,
    ID_ROWS = 100,
};

/* ---- wheels and a slider ---- */

static struct ui_wheel hours = {
    .value = 7, .min = 0, .max = 23, .step = 1, .digits = 2, .wraps = true,
    .id = ID_HOURS,
};
static struct ui_wheel minutes = {
    .value = 30, .min = 0, .max = 55, .step = 5, .digits = 2,
    .id = ID_MINUTES,
};
static struct ui_slider volume = {
    .value = 40, .min = 0, .max = 100, .step = 2, .id = ID_VOLUME,
};

static void controls_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, "Controls", false);
    ui_key_hint(&area, NULL, "Next");

    struct rect wheels = rect_cut_top(&area, area.h * 6 / 10);
    ui_wheel(rect_column(wheels, 0, 2, ui_metrics.gap), &hours);
    ui_wheel(rect_column(wheels, 1, 2, ui_metrics.gap), &minutes);

    char percent[8];
    rb->snprintf(percent, sizeof(percent), "%d%%", volume.value);
    ui_text(rect_cut_top(&area, ui_metrics.text + ui_metrics.gap), percent,
            ui_colors.text_dim, UI_CENTER);
    ui_slider(rect_cut_top(&area, ui_metrics.row), &volume);
}

static bool controls_event(const struct ui_event *event)
{
    return ui_wheel_event(&hours, event) || ui_wheel_event(&minutes, event) ||
           ui_slider_event(&volume, event);
}

static const struct ui_screen controls_screen = {
    .name = "controls", .draw = controls_draw, .event = controls_event,
};

/* ---- a ruler ---- */

static struct ui_ruler ruler = {
    .value = 120, .min = 10, .max = 400, .step = 1, .mark = 1,
    .pixels = UI_SMALL ? 3 : 6,
};

static void ruler_draw(void)
{
    struct rect area = ui_screen_area();
    char digits[8];

    ui_header(&area, "Ruler", false);
    ui_key_hint(&area, NULL, NULL);
    struct rect dial = rect_centered(area, area.w, area.h / 2);
    struct rect strip = dial;

    rb->snprintf(digits, sizeof(digits), "%d", ruler.value);
    ui_digits(rect_cut_top(&strip, dial.h * 6 / 10), digits, ui_colors.text,
              UI_CENTER);
    rect_cut_top(&strip, ui_metrics.gap);
    ui_ruler(strip, dial, &ruler);
}

static bool ruler_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_UP || event->type == UI_KEY_DOWN) {
        ui_ruler_move(&ruler, ruler.value +
                              (event->type == UI_KEY_UP ? 1 : -1));
        return true;
    }
    return ui_ruler_event(&ruler, event);
}

static const struct ui_screen ruler_screen = {
    .name = "ruler", .draw = ruler_draw, .event = ruler_event,
};

/* ---- buttons, tiles, segments, animation ---- */

static const char *const speeds[] = { "Slow", "Mid", "Fast" };
static int count, speed;
static struct ui_anim fill;

static void buttons_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header_action(&area, "Buttons", true, UI_ICON_UNDO, ID_RESET);
    ui_key_hint(&area, "Press", NULL);

    ui_button_pair(&area,
                   (struct ui_choice){ "Delete", UI_NEGATIVE, ID_DELETE },
                   (struct ui_choice){ "Count", UI_POSITIVE, ID_COUNT_UP });
    rect_cut_bottom(&area, ui_metrics.gap);
    ui_segments(ui_cut_buttons(&area), speeds,
                ARRAYLEN(speeds), speed, ID_SEGMENTS);
    rect_cut_bottom(&area, ui_metrics.gap);

    struct rect bar = rect_cut_bottom(&area, UI_SMALL ? 4 : 8);
    ui_progress(bar, ui_anim_value(&fill), ui_colors.accent);
    if (ui_anim_running(&fill))
        ui_animate(bar);
    rect_cut_bottom(&area, ui_metrics.gap);

    char text[12];
    rb->snprintf(text, sizeof(text), "%d", count);
    ui_tile(rect_column(area, 0, 2, ui_metrics.gap), "Count", text,
            ui_colors.positive, 0);

    struct rect dial = rect_column(area, 1, 2, ui_metrics.gap);
    int radius = MIN(dial.w, dial.h) / 2;
    ui_ring(rect_mid_x(dial), rect_mid_y(dial), radius, 6, ui_colors.outline);
    ui_arc(rect_mid_x(dial), rect_mid_y(dial), radius, 6, 0, count * 36 % 360,
           ui_colors.accent);
}

static void set_count(int new_count)
{
    count = new_count;
    ui_anim_retarget(&fill, count % 11 * 100, HZ / 3);
}

static void open_menu(void)
{
    static const char *const entries[] = { "Reset the count" };
    static const struct ui_app_menu menu = {
        .title = "Gallery", .entries = entries, .count = ARRAYLEN(entries),
        .help = "This shows the library's widgets.|Go back to leave.",
        .about = "The gallery of the plugin UI library.|GPL, version 2 or "
                 "later.",
    };

    if (ui_app_menu(&menu) == 0)
        set_count(0);
}

static bool buttons_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU) {
        open_menu();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    switch (event->target) {
    case ID_COUNT_UP:
        set_count(count + 1);
        break;
    case ID_RESET:
        set_count(0);
        break;
    case ID_DELETE:
        ui_toast("Nothing was deleted");
        break;
    default:
        speed = event->target - ID_SEGMENTS;
        break;
    }
    return true;
}

static const struct ui_screen buttons_screen = {
    .name = "buttons", .draw = buttons_draw, .event = buttons_event,
};

/* ---- a card, icon buttons, a toggle, page dots ---- */

#define PAGES 5

static int page;
static bool stays_awake;

static void draw_toggle_row(struct rect row)
{
    ui_target(row, ID_AWAKE);
    ui_row_background(row, ID_AWAKE);
    row = rect_inset(row, ui_metrics.gap, 0);
    ui_toggle(rect_cut_right(&row, UI_SMALL ? 20 : 44), stays_awake);
    ui_list_row(row, UI_ICON_LIGHT, "Stays on", NULL);
}

static void cards_draw(void)
{
    struct rect area = ui_screen_area();
    char text[16];

    ui_header(&area, "Card", false);
    ui_key_hint(&area, "Press", NULL);

    struct rect buttons = ui_cut_button_row(&area);
    ui_icon_button(rect_cut_left(&buttons, ui_metrics.button),
                   UI_ICON_PREVIOUS, UI_SECONDARY, ID_PREVIOUS);
    ui_icon_button(rect_cut_right(&buttons, ui_metrics.button), UI_ICON_NEXT,
                   UI_PRIMARY, ID_NEXT);
    ui_page_dots(buttons, page, PAGES);
    draw_toggle_row(rect_cut_bottom(&area, ui_metrics.row));
    rect_cut_bottom(&area, ui_metrics.gap);

    ui_card(area, 0);
    rb->snprintf(text, sizeof(text), "Page %d", page + 1);
    ui_text(area, text, ui_colors.text, UI_CENTER);
}

static bool cards_event(const struct ui_event *event)
{
    int turned = ui_swipe(event);

    if (event->type == UI_ACTIVATE && event->target == ID_AWAKE) {
        stays_awake = !stays_awake;
        return true;
    }
    if (event->type == UI_ACTIVATE)
        turned = event->target == ID_NEXT ? 1 : -1;
    page = ui_clamp(page + turned, 0, PAGES - 1);
    return turned != 0;
}

static const struct ui_screen cards_screen = {
    .name = "card", .draw = cards_draw, .event = cards_event,
};

/* ---- a message, and Rockbox's own screens for questions ---- */

static char answer[32] = "No answer yet";

static void messages_draw(void)
{
    static const struct { const char *label; int id; } buttons[] = {
        { "Confirm", ID_CONFIRM }, { "Choose", ID_CHOOSE },
        { "Write", ID_WRITE },
    };
    struct rect area = ui_screen_area();

    ui_header(&area, "Message", false);
    ui_key_hint(&area, "Open", NULL);
    for (int i = ARRAYLEN(buttons) - 1; i >= 0; i--)
        ui_button(ui_cut_button_row(&area), buttons[i].label,
                  i == 0 ? UI_PRIMARY : UI_SECONDARY, buttons[i].id);
    ui_message(area, UI_SMALL ? UI_ICON_NONE : UI_ICON_NOTE, answer, NULL);
}

static void ask(int target)
{
    static const char *const sizes[] = { "Small", "Middle", "Large" };
    char text[sizeof(answer)];
    int chosen;

    switch (target) {
    case ID_CONFIRM:
        rb->strlcpy(answer, ui_confirm("Is this a question?") ? "Yes" : "No",
                    sizeof(answer));
        break;
    case ID_CHOOSE:
        chosen = ui_choose("Size", sizes, ARRAYLEN(sizes), -1);
        if (chosen >= 0)
            rb->strlcpy(answer, sizes[chosen], sizeof(answer));
        break;
    default:
        rb->strlcpy(text, answer, sizeof(text));
        if (ui_edit_text(text, sizeof(text)))
            rb->strlcpy(answer, text, sizeof(answer));
        break;
    }
}

static bool messages_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    ask(event->target);
    return true;
}

static void messages_enter(void)
{
    ui_set_focus(ID_CONFIRM);           /* not the one drawn first */
}

static const struct ui_screen messages_screen = {
    .name = "message", .enter = messages_enter, .draw = messages_draw,
    .event = messages_event,
};

/* ---- controls over a picture ---- */

static int picture_top_height(void)
{
    return ui_metrics.header;
}

static int picture_bottom_height(void)
{
    return ui_metrics.text + 2 * ui_metrics.gap + ui_corner_rows();
}

static struct ui_overlay picture_controls = {
    .top_height = picture_top_height, .bottom_height = picture_bottom_height,
};

static void picture_draw(void)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT }, top, bottom;

    ui_fill(screen, ui_colors.accent);
    ui_circle(rect_mid_x(screen), rect_mid_y(screen), LCD_WIDTH / 4,
              ui_colors.background);
    if (!ui_overlay_draw(&picture_controls, &top, &bottom))
        return;
    ui_header(&top, "Overlay", false);
    ui_text(rect_cut_top(&bottom, ui_metrics.text), "It goes by itself",
            ui_colors.text_dim, UI_CENTER);
}

static bool picture_event(const struct ui_event *event)
{
    if (event->type != UI_TOUCH_TAP && event->type != UI_KEY_SELECT)
        return false;
    if (ui_overlay_is_shown(&picture_controls))
        ui_overlay_hide(&picture_controls);
    else
        ui_overlay_show(&picture_controls);
    return true;
}

static void picture_enter(void)
{
    ui_overlay_show(&picture_controls);
}

static void picture_tick(void)
{
    ui_overlay_tick(&picture_controls);
}

static const struct ui_screen picture_screen = {
    .name = "overlay", .enter = picture_enter, .draw = picture_draw,
    .event = picture_event, .tick = picture_tick, .tick_hz = 25,
};

/* ---- icons ---- */

static void icons_draw(void)
{
    const int columns = 6, rows = 5;
    struct rect area = ui_screen_area();

    ui_header(&area, "Icons and a long title that is cut", false);
    ui_digits(rect_cut_bottom(&area, UI_SMALL ? 16 : 30), "-0.5+67/89%",
              ui_colors.text, UI_CENTER);
    struct rect sample = rect_cut_bottom(&area, ui_metrics.text + 4);
    ui_text_run(sample.x, sample.y, "Upright", FONT_UI, false,
                ui_colors.text);
    ui_text_run(rect_mid_x(sample), sample.y, "Slanted", FONT_UI, true,
                ui_colors.text);
    for (int icon = 1; icon < UI_ICON_COUNT; icon++) {
        int cell = icon - 1;
        ui_icon(rect_centered(rect_cell(area, cell % columns, columns,
                                        cell / columns, rows, 0),
                              ui_metrics.icon, ui_metrics.icon),
                icon, ui_colors.text);
    }
}

static const struct ui_screen icons_screen = {
    .name = "icons", .draw = icons_draw,
};

/* ---- the list the gallery opens on ---- */

static const struct {
    const char *label, *value;
    enum ui_icon icon;
    const struct ui_screen *screen;
} rows[] = {
    { "Controls", "3", UI_ICON_SETTINGS, &controls_screen },
    { "Ruler", NULL, UI_ICON_NEXT, &ruler_screen },
    { "Buttons", "4", UI_ICON_CHECK, &buttons_screen },
    { "Card", NULL, UI_ICON_FILE, &cards_screen },
    { "Message", NULL, UI_ICON_NOTE, &messages_screen },
    { "Overlay", NULL, UI_ICON_PLAY, &picture_screen },
    { "Icons", NULL, UI_ICON_STAR, &icons_screen },
};

static void row_draw(struct rect r, int index, bool focused)
{
    char label[24];

    (void)focused;
    if (index < (int)ARRAYLEN(rows)) {
        ui_list_row(r, rows[index].icon, rows[index].label,
                    rows[index].value);
        return;
    }
    rb->snprintf(label, sizeof(label), "Row %d", index);
    ui_list_row(r, UI_ICON_FILE, label, "with a value");
}

static struct ui_list list = {
    .count = 40, .draw_row = row_draw, .first_id = ID_ROWS,
};

static void list_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, "Gallery", false);
    ui_key_hint(&area, "Open", NULL);
    ui_list(area, &list);
}

static bool list_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        int index = event->target - ID_ROWS;
        if (index < (int)ARRAYLEN(rows))
            ui_push(rows[index].screen);
        else
            ui_toast("Just a row");
        return true;
    }
    return ui_list_event(&list, event);
}

static const struct ui_screen list_screen = {
    .name = "list", .draw = list_draw, .event = list_event,
};

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app gallery = {
        .name = "gallery", .first = &list_screen,
    };

    (void)parameter;
    return ui_run(&gallery);
}
