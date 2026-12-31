/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "code_view.h"
#include "otp_code.h"

#define ROLL_TICKS (HZ * 3 / 10)
#define ROLL_END   256
#define FADE_MS    600                  /* to the last seconds' colour */

/* One for all: accounts with the same period change together */
static struct ui_anim roll;

/* The last code of a counted account */
static struct { int account, code; } counted = { -1, -1 };

/* ---- text ---- */

/* In two groups: "123 456", "1234 5678" */
static void format_code(char text[CODE_TEXT], int code, int digits)
{
    char plain[MOST_DIGITS + 2];
    int first = digits < 6 ? digits : digits / 2;

    if (code < 0)
        rb->strlcpy(plain, "---------", digits + 1);
    else
        rb->snprintf(plain, sizeof(plain), "%0*d", digits, code);
    rb->snprintf(text, CODE_TEXT, "%.*s%s%s", first, plain,
                 plain[first] ? " " : "", plain + first);
}

static void format_step(char text[CODE_TEXT], const struct account *account,
                        uint64_t step)
{
    format_code(text, hotp_code(account->secret, account->secret_length,
                                step, account->digits), account->digits);
}

/* ---- reading ---- */

static bool is_running(const struct account *account,
                       const struct moment *now)
{
    return account->is_timed && now->is_set && account_is_usable(account);
}

static void read_time_left(struct shown_code *shown, int left, int period)
{
    int into_last = LAST_SECONDS_MS - left;

    shown->has_time_left = true;
    shown->permille_left = left / period;
    shown->seconds_left = (left + 999) / 1000;
    if (into_last > 0)
        shown->urgency = MIN(into_last * 100 / FADE_MS, 100);
}

void code_read(struct shown_code *shown, int index, const struct moment *now)
{
    const struct account *account = &accounts.of[index];

    memset(shown, 0, sizeof(*shown));
    if (!is_running(account, now)) {
        bool has_code = !account->is_timed && counted.account == index;
        bool is_good = account->digits > 0 && account->digits <= MOST_DIGITS;
        format_code(shown->code, has_code ? counted.code : -1,
                    is_good ? account->digits : USUAL_DIGITS);
        return;
    }

    uint64_t step = moment_step(now, account);
    int left = moment_milliseconds_left(now, account);
    int age = account_period(account) * 1000 - left;

    format_step(shown->code, account, step);
    if (age < 1000 && ui_anim_running(&roll))
        format_step(shown->before, account, step - 1);
    if (left <= NEXT_CODE_MS)
        format_step(shown->next, account, step + 1);
    read_time_left(shown, left, account_period(account));
}

bool code_is_shown(const struct shown_code *shown)
{
    return shown->code[0] != '-';
}

bool code_has_changed(int index, const struct moment *before,
                      const struct moment *now)
{
    const struct account *account = &accounts.of[index];

    if (!is_running(account, now) || !before->is_set)
        return false;
    if (moment_step(before, account) != moment_step(now, account)) {
        ui_anim_start(&roll, 0, ROLL_END, ROLL_TICKS, UI_EASE_OUT);
        return true;
    }

    int left = moment_milliseconds_left(now, account);
    int left_before = moment_milliseconds_left(before, account);
    return (left <= NEXT_CODE_MS && left_before > NEXT_CODE_MS) ||
           (left <= LAST_SECONDS_MS &&
            left_before >= LAST_SECONDS_MS - FADE_MS);
}

enum accounts_result code_use_counter(int account)
{
    int code;
    enum accounts_result result = accounts_use_counter(account, &code);

    if (result == ACCOUNTS_SAVED) {
        counted.account = account;
        counted.code = code;
    }
    return result;
}

void code_forget_counted(void)
{
    counted.account = -1;
}

/* ---- drawing ---- */

static ui_color time_color(const struct shown_code *shown, ui_color usual)
{
    return ui_mix(usual, ui_colors.negative, shown->urgency);
}

static void draw_rolling(struct rect r, const struct shown_code *shown,
                         ui_color behind, enum ui_align align)
{
    int done = ui_anim_value(&roll), percent = done * 100 / ROLL_END;
    struct rect previous = ui_clip(r);

    ui_digits(rect_offset(r, 0, -r.h * done / ROLL_END), shown->before,
              ui_mix(ui_colors.negative, behind, percent), align);
    ui_digits(rect_offset(r, 0, r.h - r.h * done / ROLL_END), shown->code,
              ui_mix(behind, ui_colors.text, percent), align);
    ui_clip_restore(previous);
    ui_animate(r);
}

/* Digit by digit, as it is typed */
static void say_code(struct rect r, const char *code)
{
    char text[2 * CODE_TEXT];
    int used = 0;

    for (; *code; code++) {
        text[used++] = *code;
        text[used++] = ' ';
    }
    text[used] = '\0';
    ui_spoken(r, text);
}

void code_draw(struct rect r, const struct shown_code *shown,
               ui_color behind, enum ui_align align)
{
    if (ui_is_read()) {
        if (code_is_shown(shown))
            say_code(r, shown->code);
        return;
    }

    int height = ui_digits_fit(r.w, r.h, shown->code);

    r = rect_centered(r, r.w, height);
    if (shown->before[0] && ui_anim_running(&roll))
        draw_rolling(r, shown, behind, align);
    else
        ui_digits(r, shown->code,
                  code_is_shown(shown) ? time_color(shown, ui_colors.text)
                                       : ui_colors.text_dim, align);
}

void code_draw_ring(struct rect r, const struct shown_code *shown)
{
    int radius = MIN(r.w, r.h) / 2 - 1, x = rect_mid_x(r), y = rect_mid_y(r);
    int thickness = MAX(radius / 5, 2);
    int elapsed = 360 - 360 * shown->permille_left / 1000;

    ui_ring(x, y, radius, thickness, ui_colors.outline);
    ui_arc(x, y, radius, thickness, elapsed, 360,
           time_color(shown, ui_colors.accent));
    if (shown->urgency) {
        char seconds[4];
        rb->snprintf(seconds, sizeof(seconds), "%d", shown->seconds_left);
        ui_digits(rect_centered(r, radius, radius), seconds,
                  time_color(shown, ui_colors.text), UI_CENTER);
    }
}

void code_draw_bar(struct rect r, const struct shown_code *shown)
{
    ui_progress(r, shown->permille_left, time_color(shown, ui_colors.accent));
}
