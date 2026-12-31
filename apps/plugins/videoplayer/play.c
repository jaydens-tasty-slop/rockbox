/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: the loop that decodes ahead, shows what is due and waits for
 * keys.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#include "player.h"
#include "sound.h"
#include "stats.h"
#include "subs.h"

#define IDLE_TICKS  (HZ / 10)   /* the longest wait for a key */

/* The ring filled up, the next picture decoded */
static void decode_ahead(void)
{
    stats_report(false, playback.shown, playback.dropped, playback.bad,
                 audio_track >= 0 ? sound_ring_ms() : 0,
                 sink_latency_ms(), *delay_now());
    if (audio_track >= 0)
    {
        uint32_t started = stats_us();
        sound_fill(&movie, &audio_stream);
        stats_time(ST_SOUND, started);
    }
    if (!playback.pending && !playback.video_end)
        next_picture();
}

/* No picture is left, and no sound */
static bool played_out(void)
{
    return !playback.pending && playback.video_end && !playback.seeking &&
           (!playback.audio_clock || sound_drained());
}

/* Shows the decoded picture once it is due. Returns how long to wait. */
static long show_when_due(void)
{
    if (!playback.pending)
        return playback.video_end ? IDLE_TICKS : 0;

    int32_t early_ms = playback.pending_ms - clock_ms();
    if (early_ms > 5)
        return MIN(MAX(early_ms / (1000 / HZ), 1), IDLE_TICKS);
    stats_late(-early_ms, playback.frame_ms);
    present();
    return 0;
}

/* Paused or scanning: only the OSD moves, and a scan. Returns how long to
 * wait. */
static long step_held(void)
{
    long timeout = IDLE_TICKS;
    /* the OSD's next step, also after one just drawn: a flat wait left a
       pause's pop half open, its icon unseen */
    long next = osd_next_change();

    if (next && !TIME_BEFORE(*rb->current_tick, next))
    {
        refresh();
        next = osd_next_change();
    }
    if (next)
        timeout = MIN(timeout, MAX(next - *rb->current_tick, 0));
    if (playback.scan_dir)
    {
        scan_step();
        timeout = MIN(timeout, MAX(playback.scan_next - *rb->current_tick, 0));
    }
    return timeout;
}

/* The seek that taps or a finger aimed, once they rest. Returns false if the
 * video can't go on. */
static bool seek_when_rested(void)
{
    if (!playback.seeking ||
        !TIME_AFTER(*rb->current_tick, playback.seek_tick + SEEK_DELAY))
        return true;
    playback.seeking = false;
    return restart_at(playback.seek_ms);
}

static struct key_press read_key(long button)
{
    struct key_press press;

#ifdef HAVE_TOUCHSCREEN
    if (button & BUTTON_TOUCHSCREEN)
        return touch_event(button);
#endif
    press.key = key_of(button);
    press.event = event_of(button);
    return press;
}

/* A tap seeks, a hold scans until it is let go. Returns false if the video
 * can't go on. */
static bool seek_key(int direction, enum key_event event)
{
    if (event == EV_TAP)
        seek_tap(direction);
    else if (event == EV_HOLD)
        scan_start(direction);
    else if (event == EV_RELEASE && playback.scan_dir && !scan_end())
        return false;
    if (event != EV_REPEAT)
        refresh_if_paused();
    return true;
}

static void toast_captions(int choice)
{
    char label[32], text[48];

    label_captions(choice, label, sizeof(label));
    rb->snprintf(text, sizeof(text), "Captions: %s", label);
    osd_toast(text);
}

static void toast_audio(void)
{
    char label[32], text[48];

    label_audio(label, sizeof(label));
    rb->snprintf(text, sizeof(text), "Audio: %s", label);
    osd_toast(text);
}

static void toast_resumed(uint32_t ms)
{
    char time[16], text[32];

    osd_format_time(time, sizeof(time), ms);
    rb->snprintf(text, sizeof(text), "Resumed at %s", time);
    osd_toast(text);
}

/* The file's card, the video paused under it */
static enum result show_info(const char *path)
{
    const bool was_paused = playback.paused;

    set_paused(true);
    enum result result = file_info(path);
    if (result != R_CONTINUE)
        return result;
    touch_reset();
    set_paused(was_paused);
    refresh();
    return R_CONTINUE;
}

/* The menu, the video paused under it */
static enum result show_menu(const char *path)
{
    const bool was_paused = playback.paused;

    if (playback.pending)
        present();
    set_paused(true);
    if (playback.seeking)
    {
        playback.seeking = false;
        restart_at(playback.seek_ms);
    }
    enum result result = menu(path);
    touch_reset();
    switch (result)
    {
    case R_CONTINUE:
    case R_PLAY:
        set_paused(result == R_PLAY ? false : was_paused);
        refresh();
        return R_CONTINUE;
    case R_START:
        set_paused(false);
        return restart_at(0) ? R_CONTINUE : R_END;
    default:
        return result;
    }
}

/* Keys that act when pressed, and not again while held */
static enum result handle_press(enum key key, const char *path)
{
    switch (key)
    {
    case K_BARS:
        osd_toggle_bars();
        refresh_if_paused();
        return R_CONTINUE;
    case K_CAPTIONS:
        if (subs_count())
            toast_captions(next_captions(1));
        return R_CONTINUE;
    case K_AUDIO:
        if (has_audio_choice())
        {
            if (!next_audio(1))
                return R_END;
            toast_audio();
        }
        return R_CONTINUE;
    case K_INFO:    return show_info(path);
    case K_PREV:    return R_PREV;
    case K_NEXT:    return R_NEXT;
    case K_HOME:    return R_HOME;
    case K_QUIT:
    case K_BACK:    return R_QUIT;
    default:        return R_CONTINUE;
    }
}

static enum result handle_key(struct key_press press, const char *path)
{
    const enum key_event event = press.event;

    switch (press.key)
    {
    case K_SELECT:
        if (event == EV_TAP)
            pause_to(!playback.paused);
        return event == EV_HOLD ? show_menu(path) : R_CONTINUE;
    case K_MENU:
        return event == EV_PRESS || event == EV_HOLD ? show_menu(path)
                                                     : R_CONTINUE;
    case K_LEFT:
    case K_RIGHT:
        return seek_key(press.key == K_RIGHT ? 1 : -1, event) ? R_CONTINUE
                                                              : R_END;
    case K_UP:
    case K_DOWN:
    case K_VOL_UP:
    case K_VOL_DOWN:
        if (event == EV_PRESS || event == EV_HOLD || event == EV_REPEAT)
        {
            const bool up = press.key == K_UP || press.key == K_VOL_UP;
            rb->adjust_volume(up ? 1 : -1);
            osd_show_volume();
            refresh_if_paused();
        }
        return R_CONTINUE;
    default:
        return event == EV_PRESS ? handle_press(press.key, path) : R_CONTINUE;
    }
}

/* A button or a system event */
static enum result handle_button(long button, const char *path)
{
    if (is_play_key(button))
    {
        pause_to(!playback.paused);
        return R_CONTINUE;
    }
    const struct key_press press = read_key(button);
    if (press.event == EV_NONE)
        return R_CONTINUE;
    if (press.key == K_NONE)
        return default_event(button) == SYS_USB_CONNECTED ? R_USB : R_CONTINUE;
    return handle_key(press, path);
}

enum result play(uint32_t start, const char *path)
{
    enum result result = R_CONTINUE;

    if ((start == 0 || !restart_at(start)) && !restart_at(0))
        return R_QUIT;
    if (start)
        toast_resumed(start);
    osd_show_bars();

    while (result == R_CONTINUE)
    {
        const bool running = !playback.paused && !playback.scan_dir;
        long timeout;

        if (running)
        {
            decode_ahead();
            if (played_out())
                return R_END;
            timeout = show_when_due();
        }
        else
            timeout = step_held();
        if (!seek_when_rested())
            return R_END;
        rb->reset_poweroff_timer();

        uint32_t started = stats_us();
        long button = rb->button_get_w_tmo(timeout);
        if (running)
            stats_time(ST_WAIT, started);
        if (button != BUTTON_NONE)
            result = handle_button(button, path);
    }
    playback.stop_ms = playback.pos;
    return result;
}
