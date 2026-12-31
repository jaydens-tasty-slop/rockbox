/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Camera: photos, and videos with sound. This file is the app around the
 * screens. device.h is where a player's camera comes in, and memory.h says
 * what is kept where. */
#include "camera.h"
#include "avi_repair.h"
#include "memory.h"
#include "roll.h"
#include "saved.h"

#define POLL_HZ 25

static enum plugin_status leave_status = PLUGIN_OK;

void camera_leave_for(enum plugin_status status)
{
    leave_status = status;
    ui_quit();
}

void camera_menu(const char *title)
{
    static const struct ui_app_menu shared = {
        .help =
#if UI_TOUCH
            "The large button takes a photo, or starts and stops a video. "
            "Photo and Video above it change between the two.|"
            "The round picture at the left opens what you have taken. Swipe "
            "there for older ones.|"
            "The button at the right is the self-timer, or the sound of a "
            "video.|"
            "The volume keys take a photo too.|"
            "The screen shows the middle: a photo may have a little more "
            "above and below.|"
#else
            "Select takes a photo, or starts and stops a video. Up and Down "
            "change between the two.|"
            "Right shows what you have taken, and there Right goes to older "
            "ones.|"
            "Hold Select for the settings. Left leaves.|"
#endif
            "Photos and videos are in the folder DCIM on the card. Nothing is "
            "ever written over.|"
            "The camera switches itself off after two minutes without use, "
            "and whenever you leave its screen.",
        .about =
            "Camera, for Rockbox. GPL version 2 or later.|"
            "Videos are Motion JPEG in AVI files, which computers and "
            "Rockbox's Video Player play.",
    };
    struct ui_app_menu menu = shared;

    menu.title = title;
    ui_app_menu(&menu);
}

/* The newest video never got its end if the player stopped */
static bool needs_repair(void)
{
    struct shot shot = roll_newest();
    struct avi_format format;
    char path[MAX_PATH];
    uint32_t pictures = 1;

    if (!shot.is_video)
        return false;
    roll_path(&shot, path);
    return avi_read_info(path, &format, &pictures) && pictures == 0;
}

static const struct ui_screen *first_screen(void)
{
    return needs_repair() ? &repair_screen : &viewfinder_screen;
}

static void leave(enum plugin_status status)
{
    (void)status;
    viewfinder_leave();
    repair_leave();
    saved_save();
    memory_give_back();
}

enum plugin_status plugin_start(const void *parameter)
{
    static struct ui_app camera = {
        .name = "camera", .poll = viewfinder_poll, .poll_hz = POLL_HZ,
        .leave = leave, .volume_key = viewfinder_volume_key,
        .own_backlight = true, .uses_plugin_buffer = true,
        .without_now_playing = true, .leaves_before_usb = true,
    };
    enum plugin_status status;

    (void)parameter;
    saved_load();
    roll_init();
    if (!memory_take()) {
        ui_splash(2 * HZ, "Too little memory for the camera");
        return PLUGIN_ERROR;
    }
    camera.first = first_screen();
    status = ui_run(&camera);
    /* Home or USB may have come first */
    return status == PLUGIN_OK ? leave_status : status;
}
