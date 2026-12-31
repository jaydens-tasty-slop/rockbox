/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The first screen: all accounts. Where there is room each shows its code;
 * on the smallest screens the chosen one does, in a panel over the list. */
#include "authenticator.h"
#include "code_view.h"
#include "view_state.h"
#include "zones.h"

#define TICK_HZ 5

enum { ID_NOTICE = 1, ID_ADD, ID_TIME, ID_ROWS = 100 };

/* With keys these come after the accounts; by touch they have places of
 * their own */
enum extra_row { ROW_ADD, ROW_TIME, EXTRA_ROWS };

static struct moment now;

static void draw_row(struct rect r, int index, bool focused);
static struct ui_list list = { .draw_row = draw_row, .first_id = ID_ROWS };

/* ---- what is wrong, if anything ---- */

static const char *notice(void)
{
    static const ui_text_id file_notices[] = {
        [ACCOUNTS_DAMAGED] = AUTHENTICATOR_FILE_DAMAGED,
        [ACCOUNTS_UNREADABLE] = AUTHENTICATOR_ACCOUNTS_UNREADABLE,
        [ACCOUNTS_TOO_MANY] = AUTHENTICATOR_TOO_MANY,
        /* if a save was cut off too, the file is a mix of old and new */
        [ACCOUNTS_CARD_FAULT] = UI_SMALL ? AUTHENTICATOR_CARD_FAULT_SHORT
                                         : AUTHENTICATOR_CARD_FAULT,
    };

    if (accounts.state != ACCOUNTS_READY)
        return ui_tr(file_notices[accounts.state]);
    if (!now.is_set)
        return ui_tr(AUTHENTICATOR_SET_CLOCK_FIRST);
    if (!view_state.zone_is_chosen)
        return ui_tr(AUTHENTICATOR_CHOOSE_ZONE);
    return NULL;
}

static void repair_file(void)
{
    code_forget_counted();              /* the accounts may be others then */
    if (accounts.state == ACCOUNTS_UNREADABLE ||
        accounts.state == ACCOUNTS_CARD_FAULT)
        accounts_reload();
    else if (accounts.state == ACCOUNTS_DAMAGED &&
             ui_confirm(ui_tr(AUTHENTICATOR_SET_ASIDE_ASK)))
        was_saved(accounts_set_damaged_aside());
}

static void act_on_notice(void)
{
    if (accounts.state != ACCOUNTS_READY)
        repair_file();
    else if (!now.is_set)
        time_open();
    else
        zone_open();
}

/* ---- layout ---- */

struct layout {
    struct rect notice, panel, list, time;
};

static int ring_size(void)
{
    return UI_TOUCH ? ui_metrics.target * 3 / 4 : ui_metrics.icon * 2;
}

/* The name, and digits somewhat higher than it */
static int account_row_height(void)
{
    return ui_metrics.text * 9 / 4 + ui_metrics.gap * 2;
}

static struct layout lay_out(void)
{
    struct layout layout = { .notice = { 0 } };
    struct rect area = ui_screen_area();
    const char *text = notice();

    rect_cut_top(&area, ui_metrics.header);
    if (text) {
        int width = area.w - 2 * ui_metrics.gap;
        layout.notice = rect_cut_top(&area, 2 * ui_metrics.gap +
                                     ui_text_wrapped_height(width, text));
        rect_cut_top(&area, ui_metrics.gap);
    }
    if (UI_SMALL && accounts.count > 0) {
        layout.panel = rect_cut_top(&area, 2 * ui_metrics.text +
                                           5 * ui_metrics.gap);
        rect_cut_top(&area, ui_metrics.gap / 2);
    }
    if (UI_TOUCH)
        layout.time = rect_cut_bottom(&area, ui_metrics.row);
    layout.list = area;
    return layout;
}

/* ---- the parts ---- */

static void draw_notice(struct rect r)
{
    if (rect_is_empty(r))
        return;
    ui_card(r, ID_NOTICE);
    if (!ui_is_focused(ID_NOTICE))
        ui_outline_round(r, ui_metrics.radius, UI_SMALL ? 1 : 2,
                         ui_colors.negative);
    ui_text_wrapped(rect_inset(r, ui_metrics.gap, ui_metrics.gap), notice(),
                    ui_colors.text, UI_CENTER);
}

static void draw_name(struct rect r, const char *name)
{
    struct name_parts parts;

    split_name(&parts, name);
    ui_text(rect_cut_left(&r, MIN(ui_text_width(parts.site), r.w)),
            parts.site, ui_colors.text, UI_LEFT);
    rect_cut_left(&r, ui_metrics.gap);
    if (!rect_is_empty(r))
        ui_text(r, parts.user, ui_colors.text_dim, UI_LEFT);
}

/* The name over the code, and the ring at the right */
static void draw_account_row(struct rect r, int index, bool focused)
{
    struct shown_code shown;
    struct rect side = rect_cut_right(&r, ring_size());

    code_read(&shown, index, &now);
    if (shown.has_time_left)
        code_draw_ring(side, &shown);
    else
        ui_icon(rect_centered(side, ui_metrics.icon, ui_metrics.icon),
                UI_ICON_FORWARD, ui_colors.text_dim);
    rect_cut_right(&r, ui_metrics.gap);

    r = rect_centered(r, r.w, account_row_height() - ui_metrics.gap * 3 / 2);
    draw_name(rect_cut_top(&r, ui_metrics.text), accounts.of[index].name);
    rect_cut_top(&r, ui_metrics.gap / 2);
    if (code_is_shown(&shown))
        code_draw(r, &shown,
                  focused ? ui_colors.surface_high : ui_colors.background,
                  UI_LEFT);
    else
        ui_text(r, ui_tr(AUTHENTICATOR_NO_CODE), ui_colors.text_dim, UI_LEFT);
}

static void draw_line_under(struct rect r)
{
    ui_fill(rect_cut_bottom(&r, 1), ui_colors.outline);
}

static void draw_time_row(struct rect r)
{
    const char *label = ui_tr(AUTHENTICATOR_TIME);
    char time[32], zone[ZONE_TEXT], both[sizeof(time) + ZONE_TEXT + 2];
    int room = r.w - ui_metrics.icon - 2 * ui_metrics.gap -
               ui_text_width(label);

    if (now.is_set)
        ui_format_clock(time, sizeof(time), now.local.tm_hour,
                        now.local.tm_min);
    else
        rb->strlcpy(time, ui_tr(AUTHENTICATOR_NOT_SET), sizeof(time));
    write_zone(zone, accounts.zone);
    rb->snprintf(both, sizeof(both), "%s, %s", time, zone);
    ui_list_row(r, UI_ICON_CLOCK, label, text_that_fits(room, both, time));
}

static void draw_row(struct rect r, int index, bool focused)
{
    int extra = index - accounts.count;

    if (extra == ROW_ADD)
        ui_list_row(r, UI_ICON_PLUS, ui_tr(AUTHENTICATOR_ADD_SHORT), NULL);
    else if (extra == ROW_TIME)
        draw_time_row(r);
    else if (UI_SMALL)
        draw_name(r, accounts.of[index].name);
    else {
        draw_line_under(r);
        draw_account_row(r, index, focused);
    }
}

/* On the smallest screens: the code of the chosen account */
static void draw_panel(struct rect r)
{
    struct shown_code shown;
    struct rect line;
    char seconds[24], widest[24];

    ui_card(r, 0);
    r = rect_inset(r, 2 * ui_metrics.gap, ui_metrics.gap);
    code_read(&shown, view_state.account, &now);

    line = rect_cut_bottom(&r, ui_metrics.text);
    if (shown.has_time_left) {
        const char *format = ui_tr(AUTHENTICATOR_SECONDS);
        rb->snprintf(seconds, sizeof(seconds), format,
                     (unsigned)shown.seconds_left);
        rb->snprintf(widest, sizeof(widest), format, 88888u);
        ui_text(rect_cut_right(&line, ui_text_width(widest)), seconds,
                ui_colors.text, UI_RIGHT);
        code_draw_bar(rect_centered(line, line.w, 3), &shown);
    } else
        ui_text(line, ui_tr(code_is_shown(&shown) ? AUTHENTICATOR_ONCE_SHORT
                                                  : AUTHENTICATOR_NO_CODE),
                ui_colors.text_dim, UI_CENTER);
    rect_cut_bottom(&r, ui_metrics.gap / 2);
    code_draw(r, &shown, ui_colors.surface, UI_CENTER);
}

static void draw_empty(struct rect r)
{
    struct rect button = ui_cut_button_row(&r);

    ui_button(button, ui_tr(AUTHENTICATOR_ADD), UI_PRIMARY, ID_ADD);
    ui_message(r, UI_SMALL ? UI_ICON_NONE : UI_ICON_LOCK,
               ui_tr(AUTHENTICATOR_EMPTY), ui_tr(AUTHENTICATOR_EMPTY_HOW));
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = lay_out();
    bool is_empty = accounts.count == 0;

    ui_header_action(&area, ui_tr(is_empty ? AUTHENTICATOR_NAME
                                           : AUTHENTICATOR_CODES), true,
                     is_empty ? UI_ICON_NONE : UI_ICON_PLUS, ID_ADD);
    draw_notice(layout.notice);
    if (UI_TOUCH) {
        struct rect row = rect_inset(layout.time, ui_metrics.gap, 0);
        ui_target(layout.time, ID_TIME);
        if (ui_is_pressed(ID_TIME))
            ui_fill_round(layout.time, ui_metrics.radius,
                          ui_colors.surface_high);
        draw_time_row(row);
    }
    if (is_empty) {
        draw_empty(layout.list);
        return;
    }
    if (UI_SMALL)
        draw_panel(layout.panel);
    list.count = accounts.count + (UI_TOUCH ? 0 : EXTRA_ROWS);
    ui_list(layout.list, &list);
}

/* ---- the time goes on ---- */

static void redraw_time_left(const struct layout *layout)
{
    struct rect rings = layout->list;

    if (UI_SMALL)
        ui_redraw_rect(layout->panel);
    else
        ui_redraw_rect(rect_cut_right(&rings, ring_size() +
                                              2 * ui_metrics.gap));
}

static void tick(void)
{
    struct moment before = now;
    struct layout layout = lay_out();
    bool has_changed = false;

    now = moment_now();
    if (now.is_set != before.is_set ||
        now.local.tm_min != before.local.tm_min) {
        ui_redraw();
    }
    for (int i = 0; i < accounts.count; i++)
        has_changed |= code_has_changed(i, &before, &now);
    if (has_changed)
        ui_redraw_rect(UI_SMALL ? layout.panel : layout.list);
    else
        redraw_time_left(&layout);
}

/* Other screens go to other accounts */
static void focus_on_account(void)
{
    int row = ui_focus() - ID_ROWS;

    if (row >= 0 && row < accounts.count)
        ui_set_focus(ID_ROWS + view_state.account);
}

static void enter(void)
{
    now = moment_now();
    view_state.account = ui_clamp(view_state.account, 0, accounts.count - 1);
    list.selected = view_state.account;
    focus_on_account();
    if (!UI_SMALL)
        list.row_height = account_row_height();
}

/* ---- events ---- */

static bool ask_to_remove_all(void)
{
    char count[12];

    if (accounts.count == 0)
        return accounts_have_aside() &&
               ui_confirm(ui_tr(AUTHENTICATOR_DELETE_DAMAGED_ASK));
    rb->snprintf(count, sizeof(count), "%d", accounts.count);
    return ui_confirm_name(ui_tr(AUTHENTICATOR_DELETE_ALL_ASK), count);
}

static void remove_all(void)
{
    if (!ask_to_remove_all() ||
        !ui_confirm(ui_tr(AUTHENTICATOR_LOSE_ALL_ASK)) ||
        !was_saved(accounts_remove_all()))
        return;
    code_forget_counted();
    ui_toast(ui_tr(accounts_remove_aside() ? AUTHENTICATOR_ALL_DELETED
                                           : AUTHENTICATOR_DAMAGED_LEFT));
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(AUTHENTICATOR_ADD), ui_tr(AUTHENTICATOR_TIME_AND_ZONE),
        ui_tr(AUTHENTICATOR_DELETE_ALL),
    };
    static void (*const actions[])(void) = {
        add_open, time_open, remove_all,
    };
    int chosen = authenticator_menu(ui_tr(AUTHENTICATOR_NAME), entries,
                                    ARRAYLEN(entries));

    if (chosen >= 0)
        actions[chosen]();
}

static void activate(int target)
{
    int row = target - ID_ROWS;

    if (target == ID_NOTICE)
        act_on_notice();
    else if (target == ID_ADD || row == accounts.count + ROW_ADD)
        add_open();
    else if (target == ID_TIME || row == accounts.count + ROW_TIME)
        time_open();
    else {
        view_state.account = row;
        account_open(row);
    }
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event)) {
        if (list.selected < accounts.count &&
            view_state.account != list.selected) {
            view_state.account = list.selected;
            ui_redraw_rect(lay_out().panel);
        }
        return true;
    }
    if (event->type == UI_ACTIVATE)
        activate(event->target);
    else if (event->type == UI_KEY_MENU)
        open_menu();
    else
        return false;
    return true;
}

const struct ui_screen list_screen = {
    .name = "list", .enter = enter, .draw = draw, .event = event,
    .tick = tick, .tick_hz = TICK_HZ,
};
