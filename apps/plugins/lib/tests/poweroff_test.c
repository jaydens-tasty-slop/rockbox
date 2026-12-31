/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An app saves once when the player switches off, whatever is open over it,
 * and nothing of it is called once it has ended. */
#include "../../testing/check.h"
#include "../ui/ui_internal.h"
#include "../at_poweroff.h"
#include "redraw/library.h"
#include "redraw/panic.h"
#include <stdlib.h>

/* ---- the player ---- */

static volatile long tick;

static void set_viewport(struct viewport *viewport) { (void)viewport; }
static void set_font(int font) { (void)font; }
static void nothing(void) {}
static void update(int x, int y, int width, int height)
{
    (void)x; (void)y; (void)width; (void)height;
}
static void post(long id, intptr_t data) { (void)id; (void)data; }

const struct loop_api loop_api = { &tick, set_viewport, set_font, nothing, update,
                                   nothing, nothing, post, add_event, remove_event };

struct ui_colors ui_colors;
struct ui_metrics ui_metrics = { .row = 24, .target = 24 };

void panicf(const char *format, ...)
{
    printf("%s\n", format);
    exit(1);
}

/* clean_shutdown(), also with the core's menu open */
static void switch_off(void)
{
    send_event(SYS_EVENT_POWEROFF, NULL);
}

/* ---- the app ---- */

static int saves;
static enum plugin_status saved_for;

static void leave(enum plugin_status status)
{
    saves++;
    saved_for = status;
}

static void check_saves(int count, enum plugin_status status)
{
    CHECK_NUMBER(saves, count);
    CHECK_NUMBER(saved_for, status);
}

static void switch_off_in_app(void)
{
    switch_off();
    check_saves(1, PLUGIN_POWEROFF);
    switch_off();               /* the first one failed, and the app went on */
    check_saves(2, PLUGIN_POWEROFF);
}

static void switch_off_in_overlay(void)
{
    saves = 0;
    ui_step_aside();
    switch_off();
    CHECK_NUMBER(saves, 0);
    ui_step_back();
    switch_off();
    check_saves(1, PLUGIN_POWEROFF);
}

static void switch_off_after_usb(void)
{
    saves = 0;
    ui_tell_app_to_leave(PLUGIN_USB_CONNECTED);
    switch_off();
    check_saves(1, PLUGIN_USB_CONNECTED);
    ui_quit();
}

enum ui_input_result ui_input_get(struct ui_event *event, int timeout)
{
    static void (*const steps[])(void) = {
        switch_off_in_app, switch_off_in_overlay, switch_off_after_usb,
    };
    static unsigned step;

    (void)event;
    if (timeout != 0 && step < ARRAYLEN(steps))
        steps[step++]();
    return UI_INPUT_NONE;
}

static void draw(void) {}

static void test_app(void)
{
    static const struct ui_screen screen = { .name = "test", .draw = draw };
    static const struct ui_app app = {
        .name = "test", .first = &screen, .leave = leave,
    };

    switch_off();
    CHECK_NUMBER(saves, 0);
    ui_run(&app);
    check_saves(1, PLUGIN_USB_CONNECTED);
    switch_off();
    CHECK_NUMBER(saves, 1);
    ui_run(&app);               /* ends at once */
    switch_off();
    CHECK_NUMBER(saves, 1);
}

/* ---- without the library's loop ---- */

static int first_saves, second_saves;

static void first(void) { first_saves++; }
static void second(void) { second_saves++; }

static void test_plugin(void)
{
    for (int i = 0; i < 100; i++)       /* more than the core has room for */
        at_poweroff(first);
    switch_off();
    CHECK_NUMBER(first_saves, 1);
    at_poweroff(second);
    switch_off();
    CHECK_NUMBER(first_saves, 1);
    CHECK_NUMBER(second_saves, 1);
    at_poweroff(NULL);                  /* as the plugin's end does */
    at_poweroff(NULL);
    switch_off();
    CHECK_NUMBER(second_saves, 1);
}

int main(void)
{
    test_app();
    test_plugin();
    return check_result();
}
