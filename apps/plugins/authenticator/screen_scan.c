/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A QR code before the player's camera. scan/ does it, as an overlay; this is
 * the screen under it, which says so if nothing came of it. */
#include "authenticator.h"
#include "scan/scan.h"

#ifdef HAVE_SCANNER
#include "view_state.h"
#include "lib/overlay.h"

enum { ID_AGAIN = 1 };

#define TICK_HZ 20

static struct scan_request request;
static ui_text_id problem;              /* 0: it is about to start */

static ui_text_id problem_of(enum scan_result result)
{
    switch (result) {
    case SCAN_NOT_FOUND:
        return AUTHENTICATOR_SCAN_NO_QR;
    case SCAN_NO_CAMERA:
        return AUTHENTICATOR_CAMERA_SILENT;
    case SCAN_NO_MEMORY:
        return AUTHENTICATOR_CAMERA_MEMORY;
    default:
        return AUTHENTICATOR_CAMERA_STOPPED;
    }
}

/* The scanner has a library of its own, without texts */
static void give_texts(void)
{
    static const ui_text_id ids[SCAN_TEXTS] = {
        [SCAN_TITLE] = AUTHENTICATOR_SCAN,
        [SCAN_HINT] = AUTHENTICATOR_SCAN_HINT,
        [SCAN_OTHER_CODE] = AUTHENTICATOR_SCAN_OTHER_CODE,
        [SCAN_CLOSER] = AUTHENTICATOR_SCAN_CLOSER,
        [SCAN_STILL] = AUTHENTICATOR_SCAN_STILL,
    };

    ui_tr_all(request.texts, ids, SCAN_TEXTS);
    ui_texts_use_english(true);
    ui_tr_all(request.spoken, ids, SCAN_TEXTS);
    ui_texts_use_english(false);
    request.is_mirrored = ui_mirrored;
}

/* The scanner uses this app's memory meanwhile: nothing here runs or is
 * read until it's back. */
static void scan(void)
{
    enum plugin_status status;

    view_state_save();                  /* the player may be switched off */
    request.memory_end = accounts.of + accounts.count;
    request.result = SCAN_FAILED;
    give_texts();
    ui_step_aside();
    status = run_overlay(&request, PLUGIN_APPS_DIR "/otp.ovl", "Scanner");
    rb->plugin_release_audio_buffer();
    ui_texts_load_again();              /* the scanner kept only what is
                                         * below memory_end */
    ui_step_back();
    ui_log("scan: status %d, result %d", (int)status, (int)request.result);

    if (request.result == SCAN_FOUND)
        problem = found_read(request.text);
    else
        problem = problem_of(request.result);
    rb->memset(request.text, 0, sizeof(request.text));
    if (status == PLUGIN_ERROR)
        problem = AUTHENTICATOR_SCANNER_MISSING;
    else if (status == PLUGIN_USB_CONNECTED)
        ui_give_card_to_usb();
    else if (status != PLUGIN_OK)
        ui_quit_to(status);
    else if (request.result == SCAN_FOUND && !problem)
        found_open(NULL);
    else if (request.result == SCAN_GIVEN_UP)
        ui_pop();
    else
        ui_say(ui_tr(problem));
}

/* Once the screen says that it starts */
static void tick(void)
{
    if (problem)
        return;
    ui_set_tick_rate(0);
    scan();
    ui_redraw();
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(AUTHENTICATOR_SCAN), false);
    if (problem)
        ui_button(ui_cut_button_row(&area), ui_tr(AUTHENTICATOR_SCAN_AGAIN),
                  UI_PRIMARY, ID_AGAIN);
    rect_cut_top(&area, ui_metrics.gap);
    ui_text_wrapped(area, ui_tr(problem ? problem
                                        : AUTHENTICATOR_CAMERA_STARTS),
                    ui_colors.text, UI_LEFT);
}

static bool event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE || event->target != ID_AGAIN)
        return false;
    problem = 0;
    ui_set_tick_rate(TICK_HZ);
    return true;
}

void scan_open(void)
{
    static const struct ui_screen scan_screen = {
        .name = "scan", .draw = draw, .event = event, .tick = tick,
        .tick_hz = TICK_HZ,
    };

    if ((rb->audio_status() & AUDIO_STATUS_PLAY) &&
            !ui_confirm(ui_tr(AUTHENTICATOR_SCANNING_STOPS_MUSIC)))
        return;
    problem = 0;
    ui_push(&scan_screen);
    ui_set_focus(ID_AGAIN);
}
#endif
