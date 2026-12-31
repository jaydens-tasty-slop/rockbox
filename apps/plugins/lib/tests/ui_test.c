/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "lib/ui/ui_format.h"
#include "lib/ui/ui_numbers.h"
#include "lib/ui/ui_path.h"
#include "lib/ui/ui_screen.h"

static struct user_settings settings;

static size_t copy_text(char *to, const char *from, size_t size)
{
    return snprintf(to, size, "%s", from);
}

static char *find_last(const char *text, int c)
{
    return strrchr(text, c);
}

static const struct plugin_api api = {
    .strlcpy = copy_text, .strrchr = find_last, .strcasecmp = strcasecmp,
    .snprintf = snprintf, .global_settings = &settings,
};
const struct plugin_api *rb = &api;

static int failures;

static void check_number(int line, int is, int should_be)
{
    if (is == should_be)
        return;
    printf("line %d: %d, not %d\n", line, is, should_be);
    failures++;
}

static void check_text(int line, const char *is, const char *should_be)
{
    if (strcmp(is, should_be) == 0)
        return;
    printf("line %d: \"%s\", not \"%s\"\n", line, is, should_be);
    failures++;
}

#define CHECK(is, should_be)      check_number(__LINE__, is, should_be)
#define CHECK_TEXT(is, should_be) check_text(__LINE__, is, should_be)

static void test_clamp(void)
{
    CHECK(ui_clamp(5, 0, 9), 5);
    CHECK(ui_clamp(-1, 0, 9), 0);
    CHECK(ui_clamp(10, 0, 9), 9);
    CHECK(ui_clamp(3, 0, -1), 0);       /* the last row of an empty list */
}

static void test_square_root(void)
{
    CHECK(ui_square_root(0), 0);
    CHECK(ui_square_root(24), 4);
    CHECK(ui_square_root(25), 5);
    CHECK(ui_square_root(65535u * 65535u - 1), 65534);
    CHECK(ui_square_root(65535u * 65535u), 65535);
    CHECK(ui_square_root(0xffffffffu), 65535);
}

static void test_months(void)
{
    CHECK(ui_days_in_month(2026, 1), 31);
    CHECK(ui_days_in_month(2026, 12), 31);
    CHECK(ui_days_in_month(2026, 2), 28);
    CHECK(ui_days_in_month(2028, 2), 29);
    CHECK(ui_days_in_month(2100, 2), 28);
    CHECK(ui_days_in_month(2000, 2), 29);
}

static void test_times(void)
{
    char text[16];

    settings.timeformat = 0;
    CHECK_TEXT(ui_format_seconds(text, sizeof(text), 0), "0:00");
    CHECK_TEXT(ui_format_seconds(text, sizeof(text), 3599), "59:59");
    CHECK_TEXT(ui_format_seconds(text, sizeof(text), 3600), "1:00:00");
    CHECK_TEXT(ui_format_seconds(text, sizeof(text), 360123), "100:02:03");
    CHECK_TEXT(ui_format_clock(text, sizeof(text), 9, 5), "09:05");
    CHECK_TEXT(ui_format_clock(text, sizeof(text), 0, 0), "00:00");

    settings.timeformat = 1;
    CHECK_TEXT(ui_format_clock(text, sizeof(text), 0, 0), "12:00 AM");
    CHECK_TEXT(ui_format_clock(text, sizeof(text), 11, 59), "11:59 AM");
    CHECK_TEXT(ui_format_clock(text, sizeof(text), 12, 5), "12:05 PM");
    CHECK_TEXT(ui_format_clock(text, sizeof(text), 23, 5), "11:05 PM");
}

static void check_size(int line, uint64_t bytes, const char *should_be)
{
    char text[24];

    check_text(line, ui_format_bytes(text, sizeof(text), bytes), should_be);
}

static void test_sizes(void)
{
    check_size(__LINE__, 0, "0 bytes");
    check_size(__LINE__, 1, "1 byte");
    check_size(__LINE__, 999, "999 bytes");
    check_size(__LINE__, 1000, "1 KB");
    check_size(__LINE__, 12345, "12 KB");
    check_size(__LINE__, 5 * 1024 * 1024, "5 MB");
    check_size(__LINE__, 5 * 1024 * 1024 + 300000, "5.3 MB");
    check_size(__LINE__, 32000000000, "29.8 GB");
    check_size(__LINE__, 256000000000, "238 GB");
}

static void test_paths(void)
{
    char title[8];

    CHECK_TEXT(path_name("/Songs/One.mp3"), "One.mp3");
    CHECK_TEXT(path_name("One.mp3"), "One.mp3");
    CHECK_TEXT(path_name("/Songs/"), "");
    CHECK_TEXT(path_title(title, sizeof(title), "/a.b/One.mp3"), "One");
    CHECK_TEXT(path_title(title, sizeof(title), "/a.b/One"), "One");
    CHECK_TEXT(path_title(title, sizeof(title), "/a/.name"), ".name");
    CHECK_TEXT(path_title(title, sizeof(title), "/a/Long name.mp3"),
               "Long na");
    CHECK(path_ends_with("/a/One.MP3", ".mp3"), true);
    CHECK(path_ends_with("/a/One.mp34", ".mp3"), false);
    CHECK(path_ends_with("/a/mp3", ".mp3"), false);
}

/* A finger that landed in the middle and lifts `across` and `down` from
 * there, `speed` pixels a second to the right */
static struct ui_event lifted(int across, int down, int speed)
{
    return (struct ui_event){
        .type = UI_TOUCH_UP, .start_x = 120, .start_y = 160,
        .x = 120 + across, .y = 160 + down, .velocity_x = speed,
    };
}

static int swipe(int across, int down, int speed)
{
    struct ui_event event = lifted(across, down, speed);

    return ui_swipe(&event);
}

static void test_swipe(void)
{
    struct ui_event event;

    CHECK(swipe(-25, 3, -600), 1);      /* a short flick */
    CHECK(swipe(25, -3, 600), -1);
    CHECK(swipe(-25, 3, -100), 0);      /* as short, but slow */
    CHECK(swipe(-39, 0, 0), 0);         /* a slow drag: a sixth is 40 */
    CHECK(swipe(-40, 0, 0), 1);
    CHECK(swipe(40, 0, 0), -1);
    CHECK(swipe(-80, 0, 50), 1);        /* it trembles as it lifts */
    CHECK(swipe(-80, 0, 400), 0);       /* on its way back */
    CHECK(swipe(80, 0, -400), 0);
    CHECK(swipe(-60, 61, -600), 0);     /* more down than across */
    CHECK(swipe(-60, 59, -600), 1);
    CHECK(swipe(-60, -60, -600), 0);
    CHECK(swipe(-4, 0, -300), 0);       /* a tap or a hold that slips */
    CHECK(swipe(16, 0, 300), 0);
    CHECK(swipe(0, 0, 0), 0);

    event = lifted(-80, 0, -600);
    event.from_edge = true;
    CHECK(ui_swipe(&event), 0);
    event = lifted(-80, 0, -600);
    event.type = UI_TOUCH_DRAG;         /* not lifted yet */
    CHECK(ui_swipe(&event), 0);
}

int main(void)
{
    test_clamp();
    test_square_root();
    test_months();
    test_times();
    test_sizes();
    test_paths();
    test_swipe();
    printf("%d failures\n", failures);
    return failures > 0;
}
