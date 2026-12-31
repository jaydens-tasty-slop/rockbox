/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The player as a USB remote control for a computer: this file waits for the
 * cable, pages.c is what it does then. */
#include "plugin.h"
#include "lib/ui/ui.h"
#include "fake_usb_remote.h"
#include "pages.h"
#include "reports.h"
#include "plugintexts/remote.h"
#include "plugintexts/remote_english.h"

#define POLL_HZ     50

static const struct usb_remote_api *usb;
static struct sender sender;
static enum usb_remote_state state;

const char *remote_host_name(void) { return ui_tr(REMOTE_COMPUTER); }

static void poll(void)
{
    enum usb_remote_state before = state;

    state = usb->state();
    if (state == USB_REMOTE_UP)
        reports_send();
    if (state == before)
        return;
    ui_log("state %d", state);
    if (state == USB_REMOTE_UP)
    {
        reports_begin(&sender);
        ui_push(&remote_screen);
    }
    else if (ui_current() == &remote_screen)
        ui_pop();
    ui_redraw();
}

static void waiting_draw(void)
{
    struct rect area = ui_screen_area();
    enum ui_icon icon = UI_SMALL ? UI_ICON_NONE : UI_ICON_FORWARD;

    ui_header(&area, ui_tr(REMOTE_NAME), true);
    ui_key_hint(&area, NULL, ui_tr(REMOTE_MENU));
    if (state == USB_REMOTE_UNPLUGGED)
        ui_message(area, icon, ui_tr(REMOTE_PLUG_IN),
                   ui_tr(REMOTE_PLUG_IN_WHY));
    else
        ui_message(area, UI_ICON_MORE, ui_tr(REMOTE_WAITING),
                   ui_tr(REMOTE_WAITING_HELP));
}

static void open_menu(void)
{
    struct ui_app_menu menu = {
        .title = ui_tr(REMOTE_NAME), .help = ui_tr(REMOTE_HELP),
    };

    ui_app_menu(&menu);
}

static bool waiting_event(const struct ui_event *event)
{
    if (event->type != UI_KEY_MENU && event->type != ui_onward_key())
        return false;
    open_menu();
    return true;
}

/* Back from the pages: there is only one computer to go back to, so leave */
static void waiting_enter(void)
{
    if (state == USB_REMOTE_UP && usb->state() == USB_REMOTE_UP)
        ui_quit();
}

static const struct ui_screen waiting_screen = {
    .name = "waiting", .enter = waiting_enter, .draw = waiting_draw,
    .event = waiting_event, .keep_awake = true,
};

static void leave(enum plugin_status status)
{
    (void)status;
    if (usb->state() == USB_REMOTE_UP)
        reports_finish();
    usb->close();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app = {
        .name = "remote", .first = &waiting_screen, .poll = poll,
        .poll_hz = POLL_HZ, .leave = leave, .texts = &remote_texts,
    };

    (void)parameter;
    usb = usb_remote_api();
    sender = (struct sender) { usb->key, usb->media, usb->mouse };
    usb->open();
    return ui_run(&app);
}
