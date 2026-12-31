/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Authenticator: the codes that sites ask for after the password. */
#include "authenticator.h"
#include "code_view.h"
#include "view_state.h"
#include "plugintexts/authenticator_english.h"

int authenticator_menu(const char *title, const char *const *entries,
                       int count)
{
    const struct ui_app_menu menu = {
        .title = title, .entries = entries, .count = count,
        .help = ui_tr(AUTHENTICATOR_HELP),
#ifndef HAVE_NO_VOICE
        .help_part = ui_tr(AUTHENTICATOR_HELP_VOICE),
#else
        .help_part = "",
#endif
        .about = ui_tr(AUTHENTICATOR_ABOUT),
    };

    return ui_app_menu(&menu);
}

bool plain_menu_event(const char *title, const struct ui_event *event)
{
    if (event->type != UI_KEY_MENU)
        return false;
    authenticator_menu(title, NULL, 0);
    return true;
}

bool was_saved(enum accounts_result result)
{
    static const ui_text_id reasons[] = {
        [ACCOUNTS_NOT_SAVED] = UI_SMALL ? AUTHENTICATOR_NOT_SAVED_SHORT
                                        : AUTHENTICATOR_NOT_SAVED,
        [ACCOUNTS_HALF_SAVED] = UI_SMALL ? AUTHENTICATOR_HALF_SAVED_SHORT
                                         : AUTHENTICATOR_HALF_SAVED,
        [ACCOUNTS_READ_ONLY] = AUTHENTICATOR_READ_ONLY,
        [ACCOUNTS_CHANGED_OUTSIDE] = UI_SMALL
                                     ? AUTHENTICATOR_FILE_CHANGED_SHORT
                                     : AUTHENTICATOR_FILE_CHANGED,
        [ACCOUNTS_FULL] = AUTHENTICATOR_FULL,
    };

    if (result == ACCOUNTS_SAVED)
        return true;
    ui_toast(ui_tr(reasons[result]));
    if (result == ACCOUNTS_CHANGED_OUTSIDE) {
        code_forget_counted();          /* they were read again */
        while (ui_current() != &list_screen)
            ui_pop();
    }
    return false;
}

void split_name(struct name_parts *parts, const char *name)
{
    const char *colon = rb->strchr(name, ':'), *user = colon;

    rb->strlcpy(parts->site, name, sizeof(parts->site));
    parts->user[0] = '\0';
    if (!colon || colon == name || !colon[1])
        return;
    parts->site[colon - name] = '\0';
    do {
        user++;
    } while (*user == ' ');
    rb->strlcpy(parts->user, user, sizeof(parts->user));
}

void write_zone(char text[ZONE_TEXT], int32_t seconds)
{
    char *whole_hours;

    format_zone(text, seconds);
    whole_hours = ui_is_read() ? rb->strstr(text, ":00") : NULL;
    if (whole_hours)
        *whole_hours = '\0';
}

const char *text_that_fits(int width, const char *text,
                           const char *short_text)
{
    return ui_is_read() || ui_text_width(text) <= width ? text : short_text;
}

void draw_advice(struct rect r, const char *text)
{
    if (ui_text_wrapped_height(r.w, text) <= r.h)
        ui_text_wrapped(r, text, ui_colors.text_dim, UI_LEFT);
}

static void leave(enum plugin_status status)
{
    (void)status;
    view_state_save();
}

enum plugin_status plugin_start(const void *parameter)
{
    static struct ui_app authenticator = {
        .name = "authenticator", .first = &list_screen, .leave = leave,
        .may_leave = edit_may_leave,
        .uses_plugin_buffer = true, .texts = &authenticator_texts,
    };
    size_t size;
    void *memory;

    (void)parameter;
    ui_texts_load(authenticator.texts);
    memory = ui_plugin_memory(&size);
    ui_say_times_of_day(true);
    accounts_load(memory, size);
    view_state_load();
    ui_log("%d accounts, state %d", accounts.count, (int)accounts.state);
    if (view_state_zone_is_doubtful())
        authenticator.first = &old_zone_screen;
    return ui_run(&authenticator);
}
