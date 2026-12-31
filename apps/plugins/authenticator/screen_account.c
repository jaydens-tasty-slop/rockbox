/* SPDX-License-Identifier: GPL-2.0-or-later */
/* One account: its code as large as it goes. */
#include "authenticator.h"
#include "code_view.h"
#include "otpauth.h"
#include "view_state.h"

#define TICK_HZ     10                  /* the bar is long */
#define SLIDE_TICKS (HZ / 5)

enum { ID_NEXT_CODE = 1, ID_EDIT };

/* The account is view_state.account, so the list goes along */
static struct moment now;
static struct ui_anim slide;            /* pixels, from the next or last one */

static const struct account *account(void)
{
    return &accounts.of[view_state.account];
}

/* ---- layout ---- */

struct layout { struct rect user, code, bar, note, next, buttons; };

static struct layout lay_out(void)
{
    struct layout layout;
    struct rect area = ui_screen_area();
    int gap = ui_metrics.gap;

    rect_cut_top(&area, ui_metrics.header);
    layout.buttons = ui_cut_button_row(&area);
    area = rect_centered(area, area.w,
                         MIN(area.h, area.w / 2 + 4 * ui_metrics.text));
    layout.user = rect_cut_top(&area, ui_metrics.text);
    rect_cut_top(&area, UI_SMALL ? 0 : gap);
    /* with few lines the code needs the room of the next one */
    layout.next = rect_cut_bottom(&area, ui_has_few_lines()
                                         ? 0 : ui_metrics.text + gap);
    layout.note = rect_cut_bottom(&area, ui_metrics.text + gap);
    layout.bar = rect_cut_bottom(&area, UI_SMALL ? 4 : 6);
    rect_cut_bottom(&area, gap);
    layout.code = area;
    return layout;
}

/* ---- drawing ---- */

static void draw_timed(const struct layout *layout,
                       const struct shown_code *shown)
{
    char text[64];

    code_draw_bar(layout->bar, shown);
    rb->snprintf(text, sizeof(text), ui_tr(AUTHENTICATOR_SECONDS_LEFT),
                 shown->seconds_left);
    ui_text(layout->note, text, ui_colors.text, UI_CENTER);
    if (shown->next[0] && layout->next.h > 0 && !ui_is_read()) {      /* two codes would confuse */
        rb->snprintf(text, sizeof(text), ui_tr(AUTHENTICATOR_COMING_CODE),
                     shown->next);
        ui_text(layout->next, text, ui_colors.text_dim, UI_CENTER);
    }
}

static void draw_counted(const struct layout *layout,
                         const struct shown_code *shown)
{
    bool has_code = code_is_shown(shown);
    struct rect r = rect_union(layout->note, layout->next);
    const char *note = ui_tr(AUTHENTICATOR_ONCE_HOW);
    char number[NUMBER_TEXT], text[96];

    if (has_code) {
        /* the file has the counter of the code after this one */
        write_number(number, account()->counter_or_period - 1);
        rb->snprintf(text, sizeof(text), ui_tr(AUTHENTICATOR_CODE_NUMBER),
                     number);
        note = text;
    } else if (ui_text_wrapped_height(r.w, note) > r.h)
        note = ui_words_that_fit(r, ui_tr(AUTHENTICATOR_ONCE),
                                 ui_tr(AUTHENTICATOR_ONCE_SHORT));
    ui_text_wrapped(r, note, ui_colors.text_dim, UI_CENTER);
}

static void draw_buttons(struct rect r)
{
    const char *edit_label = ui_tr(LANG_EDIT);

    if (account()->is_timed) {
        ui_button(r, edit_label, UI_SECONDARY, ID_EDIT);
        return;
    }
    struct rect edit = rect_cut_right(&r, ui_text_width(edit_label) +
                                          4 * ui_metrics.gap);
    rect_cut_right(&r, ui_metrics.gap);
    ui_button(edit, edit_label, UI_SECONDARY, ID_EDIT);
    ui_button(r, ui_line_that_fits(r.w - 2 * ui_metrics.gap,
                                   ui_tr(AUTHENTICATOR_NEXT_CODE),
                                   ui_tr(AUTHENTICATOR_NEXT_CODE_SHORT)),
              UI_PRIMARY, ID_NEXT_CODE);
}

static void draw_note(const struct layout *layout,
                      const struct shown_code *shown)
{
    struct rect r = rect_union(layout->note, layout->next);

    if (!account_is_usable(account()))
        ui_text_wrapped(r, ui_tr(AUTHENTICATOR_MISSING), ui_colors.negative,
                        UI_CENTER);
    else if (shown->has_time_left)
        draw_timed(layout, shown);
    else if (account()->is_timed)
        ui_text_wrapped(r, ui_tr(AUTHENTICATOR_CLOCK_NOT_SET),
                        ui_colors.negative, UI_CENTER);
    else
        draw_counted(layout, shown);
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    struct layout layout = lay_out();
    struct name_parts parts;
    struct shown_code shown;

    split_name(&parts, account()->name);
    code_read(&shown, view_state.account, &now);
    ui_header(&area, parts.site, true);
    ui_text(layout.user, parts.user, ui_colors.text_dim, UI_CENTER);
    draw_buttons(layout.buttons);
    draw_note(&layout, &shown);
    ui_say_changes(layout.code);
    if (!code_is_shown(&shown))
        ui_spoken(layout.code, "No code yet");
    code_draw(rect_offset(layout.code, ui_anim_value(&slide), 0), &shown,
              ui_colors.background, UI_CENTER);
    if (ui_anim_running(&slide)) {
        struct rect wide = { 0, layout.code.y, LCD_WIDTH, layout.code.h };
        ui_animate(wide);
    }
}

/* ---- the time goes on ---- */

static void tick(void)
{
    struct moment before = now;
    struct layout layout = lay_out();

    now = moment_now();
    if (code_has_changed(view_state.account, &before, &now) ||
        before.is_set != now.is_set)
        ui_redraw();
    else if (account()->is_timed)
        ui_redraw_rect(rect_union(layout.bar, layout.note));
}

/* ---- events ---- */

static void next_code(void)
{
    if (!account_is_usable(account())) {
        ui_toast(ui_tr(AUTHENTICATOR_MISSING));
        return;
    }
    was_saved(code_use_counter(view_state.account));
}

static bool show_other(int step)
{
    int other = view_state.account + step;

    if (other < 0 || other >= accounts.count)
        return false;
    view_state.account = other;
    ui_anim_start(&slide, ui_onward(step * LCD_WIDTH / 2), 0, SLIDE_TICKS,
                  UI_EASE_OUT);
    ui_set_focus(account()->is_timed ? ID_EDIT : ID_NEXT_CODE);
    ui_say(account()->name);    /* and then its code */
    ui_redraw();                /* never one's name with another's code */
    return true;
}

static bool event(const struct ui_event *event)
{
    int swiped = ui_onward(ui_swipe(event));

    if (swiped)
        return show_other(swiped);
    if (event->type == UI_KEY_UP || event->type == UI_KEY_DOWN) {
        show_other(event->type == UI_KEY_UP ? -1 : 1);
        return true;
    }
    if (plain_menu_event(account()->name, event))
        return true;
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_NEXT_CODE)
        next_code();
    else
        edit_open(view_state.account);
    return true;
}

static void enter(void)
{
    now = moment_now();
}

void account_open(int index)
{
    static const struct ui_screen account_screen = {
        .name = "account", .enter = enter, .draw = draw, .event = event,
        .tick = tick, .tick_hz = TICK_HZ,
    };

    view_state.account = index;
    slide.duration = 0;
    slide.to = 0;
    ui_push(&account_screen);
    ui_set_focus(account()->is_timed ? ID_EDIT : ID_NEXT_CODE);
}
