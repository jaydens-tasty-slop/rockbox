/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The player as a remote control for a computer, phone or TV: this file gets
 * it connected. What it does then is the USB remote control's, too: the pages
 * in ../../remote/. */
#include "plugin.h"
#include "lib/ui/ui.h"
#include "../multiplayer/mp_name.h"
#include "../../remote/pages.h"
#include "../../remote/reports.h"
#include "plugintexts/remote.h"
#include "plugintexts/remote_english.h"

#define POLL_HZ         50
#define REOPEN          HZ              /* tries again after so long */
#define HOSTS_MAX       8
#define HOSTS_SHOWN     (UI_SMALL ? 2 : 3)

enum { ID_FIX = 1, ID_HOSTS = 10 };

static enum { READY, OFF, IN_USE } trouble;
static enum bt_remote_state state;
static struct bt_device hosts[HOSTS_MAX];
static int host_count;
static char calling[BT_NAME_MAX];       /* whom we called last; "" */
static const char *note;                /* how the last connection ended */
static long reopen_at;
static struct sender sender;

const char *remote_host_name(void)
{
    /* the one in use comes first */
    return host_count > 0 && hosts[0].name[0] ? hosts[0].name
                                              : ui_tr(CLICKER_CONNECTED);
}

/* ---- Connecting ---- */

static void find_hosts(void)
{
    host_count = rb->bt_remote->hosts(hosts, HOSTS_MAX);
}

static void open_remote(void)
{
    reopen_at = *rb->current_tick + REOPEN;
    if (rb->bt_remote->status() == BT_STATUS_OFF)
        trouble = OFF;
    else if (rb->bt_remote->open(mp_name()))
        trouble = READY;
    else
        trouble = IN_USE;
    find_hosts();
}

static void hang_up(void)
{
    if (rb->bt_remote->state() == BT_REMOTE_UP)
    {
        reports_finish();
        rb->sleep(HZ / 10);     /* closing drops what the stack still holds */
    }
    rb->bt_remote->close();
}

static void call(int index)
{
    if (!rb->bt_remote->connect(&hosts[index].addr))
        return;
    note = NULL;
    rb->strlcpy(calling, hosts[index].name, sizeof(calling));
    ui_log("call %s", calling);
}

static void connected(void)
{
    note = NULL;
    calling[0] = '\0';
    find_hosts();
    reports_begin(&sender);
    ui_push(&remote_screen);
}

static void not_connected(enum bt_remote_state before)
{
    if (before == BT_REMOTE_UP)
        note = ui_tr(CLICKER_DISCONNECTED);
    else if (before == BT_REMOTE_CONNECTING && calling[0])
        note = ui_tr(CLICKER_NO_ANSWER);
    calling[0] = '\0';
    if (ui_current() == &remote_screen)
        ui_pop();
    find_hosts();
}

static void poll(void)
{
    enum bt_remote_state before = state;

    if (rb->bt_remote->state() == BT_REMOTE_CLOSED
        && TIME_AFTER(*rb->current_tick, reopen_at))
    {
        int trouble_before = (int)trouble;
        open_remote();
        if ((int)trouble != trouble_before)
            ui_redraw();
    }
    state = rb->bt_remote->state();
    if (state == BT_REMOTE_UP)
        reports_send();
    if (state == before)
        return;
    ui_log("state %d", state);
    if (state == BT_REMOTE_UP)
        connected();
    else if (state != BT_REMOTE_CONNECTING)
        not_connected(before);
    ui_redraw();
}

/* ---- The screen until then ---- */

static void draw_fix(struct rect area, const char *title, const char *detail,
                     const char *button)
{
    ui_button(ui_cut_buttons(&area), button, UI_PRIMARY,
              ID_FIX);
    ui_message(area, UI_ICON_BLUETOOTH, title, detail);
}

static const char *host_name(int index)
{
    return hosts[index].name[0] ? hosts[index].name : ui_tr(CLICKER_UNKNOWN);
}

static void draw_hosts(struct rect *area)
{
    for (int i = MIN(host_count, HOSTS_SHOWN) - 1; i >= 0; i--)
    {
        ui_button(ui_cut_buttons(area),
                  host_name(i), UI_SECONDARY, ID_HOSTS + i);
        rect_cut_bottom(area, ui_metrics.gap);
    }
}

static void draw_waiting(struct rect area)
{
    char text[300];
    bool new_here = host_count == 0;

    if (state == BT_REMOTE_CONNECTING)
    {
        ui_message(area, UI_ICON_MORE, ui_tr(CLICKER_CONNECTING),
                   calling[0] ? calling : NULL);
        return;
    }
    draw_hosts(&area);
    if (note)
        ui_text(rect_cut_bottom(&area, ui_metrics.text), note,
                ui_colors.negative, UI_CENTER);
    rb->snprintf(text, sizeof(text), ui_tr(new_here ? CLICKER_PAIR_HOW
                                                    : CLICKER_CONNECT_HOW),
                 mp_name());
    ui_message(area, UI_SMALL ? UI_ICON_NONE : UI_ICON_BLUETOOTH,
               ui_tr(new_here ? CLICKER_PAIR_FIRST : CLICKER_CONNECT), text);
}

static void waiting_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, "Clicker", true);
    ui_key_hint(&area, ui_tr(CLICKER_SELECT), ui_tr(REMOTE_MENU));
    if (trouble == OFF)
        draw_fix(area, ui_tr(CLICKER_OFF), NULL, ui_tr(CLICKER_TURN_ON));
    else if (trouble == IN_USE)
        draw_fix(area, ui_tr(CLICKER_IN_USE), ui_tr(CLICKER_IN_USE_BY),
                 ui_tr(CLICKER_DISCONNECT));
    else
        draw_waiting(area);
}

static void fix_trouble(void)
{
    if (trouble == OFF)
    {
        rb->splash(0, ui_tr(CLICKER_TURNING_ON));
        if (!rb->bt_remote->set_power(true))
            rb->splash(HZ * 2, ui_tr(CLICKER_NOT_STARTED));
    }
    else
        rb->bt_remote->disconnect();
    reopen_at = *rb->current_tick + HZ / 4;
}

static void forget_host(void)
{
    const char *names[HOSTS_MAX];
    int index;

    for (int i = 0; i < host_count; i++)
        names[i] = host_name(i);
    index = ui_choose(ui_tr(CLICKER_FORGET_WHICH), names, host_count, -1);
    if (index < 0)
        return;
    rb->bt_remote->forget(&hosts[index].addr);
    find_hosts();
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(CLICKER_YOUR_NAME), ui_tr(CLICKER_FORGET),
    };
    struct ui_app_menu menu = {
        .title = "Clicker", .entries = entries,
        .count = host_count > 0 ? 2 : 1,
        .help = ui_tr(CLICKER_HELP),
    };

    switch (ui_app_menu(&menu))
    {
    case 0:
        if (mp_name_edit())     /* it is found by the new one */
        {
            rb->bt_remote->close();
            reopen_at = *rb->current_tick;
        }
        break;
    case 1:
        forget_host();
        break;
    }
}

static bool waiting_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU
        || (event->type == ui_onward_key()
            && !ui_focus_can_move(event->type)))
        open_menu();
    else if (event->type != UI_ACTIVATE)
        return false;
    else if (event->target == ID_FIX)
        fix_trouble();
    else if (event->target >= ID_HOSTS
             && event->target < ID_HOSTS + host_count)
        call(event->target - ID_HOSTS);
    else
        return false;
    return true;
}

/* Back from the remote control: to choose another one */
static void waiting_enter(void)
{
    if (state != BT_REMOTE_UP)
        return;
    hang_up();
    state = BT_REMOTE_CLOSED;
    reopen_at = *rb->current_tick;
    find_hosts();
}

static const struct ui_screen waiting_screen = {
    .name = "waiting", .enter = waiting_enter, .draw = waiting_draw, .event = waiting_event,
    .keep_awake = true,
};

/* ---- */

static void leave(enum plugin_status status)
{
    (void)status;
    hang_up();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app = {
        .name = "clicker", .first = &waiting_screen, .poll = poll,
        .poll_hz = POLL_HZ, .leave = leave, .texts = &remote_texts,
    };

    (void)parameter;
    sender = (struct sender) { rb->bt_remote->key, rb->bt_remote->media,
                               rb->bt_remote->mouse };
    open_remote();
    if (trouble == READY && host_count > 0)
        call(0);
    return ui_run(&app);
}
