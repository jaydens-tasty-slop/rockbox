/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An account from a QR code, before it's added. Its secret isn't shown. */
#include "authenticator.h"
#include "import.h"
#include "otpauth.h"

enum { ID_ADD = 1, ID_LEAVE, ID_KEEP, ID_DELETE };

static struct account found;            /* cleared when it's no longer used */
static const char *picture;             /* the file it is from, or NULL */

#define MIGRATION "otpauth-migration:"

bool found_is_meant(const char *text)
{
    return !rb->strncasecmp(text, "otpauth", 7);
}

static ui_text_id problem_of(int result)
{
    static const ui_text_id problems[IMPORT_PROBLEMS] = {
        [OTPAUTH_NOT_ONE] = AUTHENTICATOR_QR_NO_ACCOUNT,
        [OTPAUTH_UNKNOWN_TYPE] = AUTHENTICATOR_QR_KIND,
        [OTPAUTH_NO_NAME] = AUTHENTICATOR_QR_NO_NAME,
        [OTPAUTH_BAD_SECRET] = AUTHENTICATOR_QR_BAD_KEY,
        [OTPAUTH_BAD_NUMBER] = AUTHENTICATOR_QR_BAD_NUMBER,
        [OTPAUTH_TWO_ON_LINE] = AUTHENTICATOR_QR_TWO,
        [OTPAUTH_OTHER_ALGORITHM] = AUTHENTICATOR_QR_NOT_SHA1,
        [IMPORT_OTHER_TYPE] = AUTHENTICATOR_QR_OTHER_TYPE,
        [IMPORT_OTHER_DIGITS] = AUTHENTICATOR_QR_OTHER_DIGITS,
        [IMPORT_OTHER_PERIOD] = AUTHENTICATOR_QR_OTHER_PERIOD,
        [IMPORT_HIGHER_COUNTER] = AUTHENTICATOR_QR_LOWER_COUNTER,
    };

    if (result == IMPORT_HERE)
        return AUTHENTICATOR_QR_HERE;
    return problems[result];
}

static void forget(void)
{
    rb->memset(&found, 0, sizeof(found));
}

ui_text_id found_read(char *text)
{
    int result;

    if (!rb->strncasecmp(text, MIGRATION, sizeof(MIGRATION) - 1))
        return AUTHENTICATOR_QR_MOVES;
    result = otpauth_read(text, &found);
    if (result == OTPAUTH_GOOD)
        result = import_find_or_name(&found);
    if (result == IMPORT_NEW)
        return 0;
    forget();
    return problem_of(result);
}

static void draw(void)
{
    struct rect area = ui_screen_area(), buttons;
    struct name_parts parts;
    char kind[128], digits[12], period[12];

    split_name(&parts, found.name);
    ui_header(&area, ui_tr(AUTHENTICATOR_ADD_ASK), false);
    buttons = ui_cut_button_row(&area);
    ui_button(rect_cut_left(&buttons, (buttons.w - ui_metrics.gap) / 2),
              ui_tr(AUTHENTICATOR_ADD_IT), UI_PRIMARY, ID_ADD);
    rect_cut_left(&buttons, ui_metrics.gap);
    ui_button(buttons, ui_tr(AUTHENTICATOR_DONT_ADD), UI_SECONDARY, ID_LEAVE);

    rb->snprintf(digits, sizeof(digits), "%d", (int)found.digits);
    rb->snprintf(period, sizeof(period), "%d", (int)account_period(&found));
    ui_format(kind, sizeof(kind), ui_tr(found.is_timed
                                        ? AUTHENTICATOR_KIND_TIMED
                                        : AUTHENTICATOR_KIND_COUNTED),
              digits, period);
    rect_cut_top(&area, ui_metrics.gap);
    rect_cut_top(&area, ui_metrics.gap +
                 ui_text_wrapped(area, parts.site, ui_colors.text, UI_LEFT));
    if (parts.user[0])
        rect_cut_top(&area, ui_metrics.gap +
                     ui_text_wrapped(area, parts.user, ui_colors.text_dim,
                                     UI_LEFT));
    ui_text_wrapped(area, kind, ui_colors.text_dim, UI_LEFT);
}

/* On to the new account's own screen, whose code can be compared */
static void show_it(void)
{
    ui_pop();
    ui_pop();
    account_open(accounts.count - 1);
}

/* ---- the picture, once the card has the account ---- */

static void draw_delete(void)
{
    struct rect area = ui_screen_area(), buttons;

    ui_header(&area, ui_tr(AUTHENTICATOR_DELETE_PICTURE), false);
    buttons = ui_cut_button_row(&area);
    ui_button(rect_cut_left(&buttons, (buttons.w - ui_metrics.gap) / 2),
              ui_tr(AUTHENTICATOR_KEEP_IT), UI_PRIMARY, ID_KEEP);
    rect_cut_left(&buttons, ui_metrics.gap);
    ui_button(buttons, ui_tr(AUTHENTICATOR_DELETE_IT), UI_SECONDARY, ID_DELETE);
    rect_cut_top(&area, ui_metrics.gap);
    ui_text_wrapped(area, ui_tr(AUTHENTICATOR_PICTURE_HAS_KEY), ui_colors.text,
                    UI_LEFT);
}

static bool delete_event(const struct ui_event *event)
{
    bool is_deleted;

    if (event->type != UI_KEY_BACK && event->type != UI_ACTIVATE)
        return false;
    if (event->type == UI_ACTIVATE && event->target == ID_DELETE) {
        is_deleted = rb->remove(picture) >= 0;
        show_it();
        ui_toast(ui_tr(is_deleted ? AUTHENTICATOR_FILE_DELETED
                                  : AUTHENTICATOR_FILE_NOT_DELETED));
    } else
        show_it();
    return true;
}

static const struct ui_screen delete_screen = {
    .name = "delete picture", .draw = draw_delete, .event = delete_event,
};

/* ---- */

static void add_it(void)
{
    if (!was_saved(accounts_add(&found))) {
        if (ui_current() == &list_screen)
            forget();
        return;
    }
    forget();
    if (picture && accounts_are_on_card()) {
        ui_replace(&delete_screen);
        ui_set_focus(ID_KEEP);
    } else
        show_it();
}

static bool event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE && event->target == ID_ADD) {
        add_it();
        return true;
    }
    if (event->type == UI_KEY_BACK || event->type == UI_ACTIVATE) {
        forget();
        ui_pop();
        return true;
    }
    return false;
}

void found_open(const char *new_picture)
{
    static const struct ui_screen found_screen = {
        .name = "found", .draw = draw, .event = event,
    };

    picture = new_picture;
    ui_replace(&found_screen);
    ui_set_focus(ID_ADD);
}
