/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: AVI, Matroska and MP4 files with MJPEG, MPEG-1/2 or raw
 * video and PCM, IMA ADPCM or MPEG audio; captions; seeking, scanning,
 * resume. Pictures follow the sound's clock.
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
#include "lib/at_poweroff.h"
#include "lib/helper.h"
#include "lib/configfile.h"
#include "videoplayer.h"
#include "sound.h"
#include "subs.h"
#include "stats.h"
#if CONFIG_KEYPAD == YP3_PAD
#include "lib/text_screen.h"
#endif

#define CFG_FILE        "videoplayer.cfg"
#define CFG_VERSION     1
#define RESUME_MIN_MS   10000   /* nearer either end: start from the top */
#define MPEG_PIECE      (4 * 1024)     /* read at a time (libmpeg2 copies) */
#define VIDEO_BUFFER_MIN (32 * 1024)
#define VIDEO_BUFFER_MAX (128 * 1024)

struct settings settings = {
    .rotation = ROTATE_CW,
    .then = THEN_NEXT,
    .captions = true,
#ifdef VIDEO_ZOOM
    .picture_size = PICTURE_FILL,
#endif
};
static const char *rotation_names[] = { "clockwise", "anticlockwise", "never" };
#ifdef VIDEO_ZOOM
static const char *size_names[] = { "fill", "fit", "original" };
#endif
static const char *then_names[] = { "stop", "next" };
static struct configdata config[] = {
    { TYPE_ENUM, 0, 3, { .int_p = &settings.rotation },
      "rotation", (char **)rotation_names },
    { TYPE_INT, -DELAY_MAX, DELAY_MAX, { .int_p = &settings.audio_delay[0] },
      "audio delay", NULL },
#ifdef HAVE_BLUETOOTH
    { TYPE_INT, -DELAY_MAX, DELAY_MAX, { .int_p = &settings.audio_delay[1] },
      "bt audio delay", NULL },
#endif
    { TYPE_ENUM, 0, 2, { .int_p = &settings.then },
      "then", (char **)then_names },
    { TYPE_BOOL, 0, 1, { .bool_p = &settings.captions }, "captions", NULL },
#ifdef VIDEO_ZOOM
    { TYPE_ENUM, 0, 3, { .int_p = &settings.picture_size },
      "picture size", (char **)size_names },
#endif
};

/* ---- memory: the plugin arena's rest, then the audio buffer ---- */

static uint8_t *pool[2];
static size_t pool_left[2];

void *player_alloc(size_t size)
{
    size = ALIGN_UP(size, 4);
    for (int i = 0; i < 2; i++)
    {
        if (pool_left[i] >= size)
        {
            void *ptr = pool[i];
            pool[i] += size;
            pool_left[i] -= size;
            return ptr;
        }
    }
    return NULL;
}

size_t largest_free(void)
{
    return MAX(pool_left[0], pool_left[1]) & ~3u;
}

static void memory_reset(void)
{
    pool[0] = rb->plugin_get_buffer(&pool_left[0]);
    pool[1] = rb->plugin_get_audio_buffer(&pool_left[1]);
    for (int i = 0; i < 2; i++)
    {
        uint8_t *aligned = (uint8_t *)ALIGN_UP((uintptr_t)pool[i], 4);
        size_t pad = aligned - pool[i];
        pool[i] = aligned;
        pool_left[i] = pool_left[i] > pad ? pool_left[i] - pad : 0;
    }
}

/* ---- files ---- */

const char *codec_name(const struct track *track)
{
    return track->codec[0] ? track->codec : "unknown";
}

static bool is_video(const char *name)
{
    static const char *const exts[] = { ".avi", ".mkv", ".mka", ".mp4", ".m4v",
                                        ".mov", ".webm",
#ifdef HAVE_VIDEOPLAYER_MPG
                                        ".mpg", ".mpeg", ".mpv", ".m2v",
#endif
                                      };
    const char *dot = rb->strrchr(name, '.');
    for (unsigned i = 0; dot && i < ARRAYLEN(exts); i++)
        if (!rb->strcasecmp(dot, exts[i]))
            return true;
    return false;
}

/* The video before (direction -1) or after (1) path in its folder, by name */
static bool sibling(const char *path, int direction, char *out, size_t size)
{
    const char *slash = rb->strrchr(path, '/');
    char folder[MAX_PATH], nearest[MAX_PATH] = "";
    if (!slash)
        return false;
    rb->strlcpy(folder, path, MIN((size_t)(slash - path) + 2, sizeof(folder)));
    DIR *dir = rb->opendir(folder);
    if (!dir)
        return false;
    struct dirent *entry;
    while ((entry = rb->readdir(dir)))
    {
        const char *name = entry->d_name;
        if (is_video(name) &&
            direction * rb->strcasecmp(name, slash + 1) > 0 &&
            (!*nearest || direction * rb->strcasecmp(name, nearest) < 0))
            rb->strlcpy(nearest, name, sizeof(nearest));
    }
    rb->closedir(dir);
    if (!*nearest)
        return false;
    rb->snprintf(out, size, "%s%s", folder, nearest);
    return true;
}

/* A card over the screen, until a key: R_QUIT, or R_USB */
static enum result message(const char *heading, const char *text)
{
    osd_draw_message(heading, text);
    rb->lcd_update();
    for (;;)
    {
        long button = rb->button_get(true);
        if (IS_SYSEVENT(button))
        {
            if (default_event(button) == SYS_USB_CONNECTED)
                return R_USB;
        }
        else if (key_of(button) != K_NONE &&
                 !(button & (BUTTON_REL | BUTTON_REPEAT)))
            return R_QUIT;
    }
}

/* What the file has against what plays; with its picture size when that
 * is what is wrong */
static enum result unsupported(const char *heading, bool size)
{
    const struct track *video = &movie.tracks[movie.video];
    const struct track *audio = NULL;       /* the default, else the first */
    char picture_size[16] = "", text[192];

    for (int i = 0; i < movie.ntracks; i++)
    {
        const struct track *track = &movie.tracks[i];
        if (track->type == TRACK_AUDIO && (!audio || track->is_default))
            audio = track;
    }
    if (size)
        rb->snprintf(picture_size, sizeof(picture_size), "%dx%d ",
                     video->video.width, video->video.height);
    rb->snprintf(text, sizeof(text), "This file: %s%s video, %s sound.\n"
                 "Plays: MJPEG video, or MPEG-1/2 up to %dx%d; MP2, PCM or "
                 "ADPCM sound.", picture_size, codec_name(video),
                 audio ? codec_name(audio) : "no",
                 MAX(LCD_WIDTH, LCD_HEIGHT), MIN(LCD_WIDTH, LCD_HEIGHT));
    return message(heading, text);
}

/* Why the file does not play */
static enum result open_error(int err)
{
    char text[64];

    if (err == DEMUX_ERR_VCODEC)
        return unsupported("Unsupported format", false);
    rb->snprintf(text, sizeof(text), "%s.", demux_strerror(err));
    return message("Can't play this video", text);
}

/* The file's own title, else its name without the extension */
static void set_video_title(const char *path)
{
    if (movie.title[0])
    {
        rb->strlcpy(video_title, movie.title, sizeof(video_title));
        return;
    }
    const char *slash = rb->strrchr(path, '/');
    rb->strlcpy(video_title, slash ? slash + 1 : path, sizeof(video_title));
    char *dot = rb->strrchr(video_title, '.');
    if (dot)
        *dot = '\0';
}

/* A plain screen: under the picture, or a message's backdrop */
static void blank_screen(void)
{
    rb->lcd_set_viewport(NULL);
    rb->lcd_set_background(LCD_BLACK);
    rb->lcd_clear_display();
    rb->lcd_update();
}

/* The video's memory: its packets, the decoder, the sound */
static bool setup_memory(void)
{
    const struct track *track = &movie.tracks[movie.video];
    const struct vformat *format = &track->video;

    if (format->codec == VC_MPEG)
        video_buffer_size = MPEG_PIECE;
    else if (format->codec == VC_MJPEG)
        video_buffer_size = MIN(MAX(largest_free() / 4, VIDEO_BUFFER_MIN),
                                VIDEO_BUFFER_MAX);
    else
    {
        const int pixel_bytes = format->codec == VC_BGR24 ? 3 : 2;
        const int stride = (format->width * pixel_bytes + 3) & ~3;
        video_buffer_size = stride * format->height;
    }
    video_buffer = player_alloc(video_buffer_size + 3);
    if (!video_buffer)
        return false;
#ifdef VIDEO_ZOOM
    video_set_picture_size(settings.picture_size);
#endif
    return video_init(track, movie.vextra, movie.vextra_len,
                      settings.rotation);
}

/* Everything for the video at path, which has a file handle for each of its
 * streams: R_CONTINUE, or once it has said why not what message() returns */
static enum result set_up(const char *path, int video_fd, int audio_fd,
                          int text_fd)
{
    if (video_fd < 0 || audio_fd < 0 || text_fd < 0)
        return message("Can't play this video", "The file does not open.");
    int error = demux_open(&movie, video_fd);
    if (error < 0)
        return open_error(error);
    if (!setup_memory())
        return unsupported("Video too big", true);

    rb->memset(&playback, 0, sizeof(playback));
    playback.frame_ms = movie.frame_us ?
                        MAX((movie.frame_us + 500) / 1000, 1) : 40;
    demux_stream_init(&movie, &video_stream, video_fd, movie.video);
    setup_audio();
    if (audio_track >= 0)
        demux_stream_init(&movie, &audio_stream, audio_fd, audio_track);
    else
        audio_stream.fd = audio_fd;
    subs_init(&movie, &video_stream, path, text_fd);
    if (settings.captions)
        subs_select(subs_default(), 0);
    set_video_title(path);
    return R_CONTINUE;
}

/* The video that plays, and whether it had a place to go on from */
static const char *playing;             /* NULL: none */
static bool had_place;

/* Where to go on next time: nowhere near either end */
static void save_resume(void)
{
    uint32_t ms = playback.stop_ms;

    if (ms < RESUME_MIN_MS ||
        (movie.duration && ms + RESUME_MIN_MS > movie.duration))
        ms = 0;
    if (ms || had_place)
        resume_set(playing, ms, (char *)video_buffer, video_buffer_size);
}

static void put_away(void)
{
    if (audio_track >= 0)
        sound_close();
    subs_close();
    video_close();
    save_resume();
    playing = NULL;
}

static void save_settings(void)
{
    configfile_save(CFG_FILE, config, ARRAYLEN(config), CFG_VERSION);
}

static void switching_off(void)
{
    if (playing)
    {
        playback.stop_ms = playback.pos;
        put_away();
    }
    save_settings();
}

/* Plays the video that set_up() got ready, and puts it all away again */
static enum result play_through(const char *path)
{
    const uint32_t resume_ms = resume_get(path);

    backlight_ignore_timeout();
    boost(true);
    stats_begin();
    touch_mode(true);
    had_place = resume_ms != 0;
    playing = path;
    enum result result = play(resume_ms, path);
    touch_mode(false);
    stats_report(true, playback.shown, playback.dropped, playback.bad,
                 audio_track >= 0 ? sound_ring_ms() : 0,
                 sink_latency_ms(), *delay_now());

    if (!playback.paused)
        boost(false);
    if (result == R_END)
        playback.stop_ms = 0;
    put_away();
    backlight_use_settings();
    return result;
}

static enum result play_file(const char *path)
{
    int video_fd = rb->open(path, O_RDONLY);
    int audio_fd = rb->open(path, O_RDONLY);
    int text_fd = rb->open(path, O_RDONLY);
    enum result result;

    memory_reset();
    osd_init();
    blank_screen();
    result = set_up(path, video_fd, audio_fd, text_fd);
    if (result == R_CONTINUE)
        result = play_through(path);
    if (text_fd >= 0)
        rb->close(text_fd);
    if (audio_fd >= 0)
        rb->close(audio_fd);
    if (video_fd >= 0)
        rb->close(video_fd);
    return result;
}

enum plugin_status plugin_start(const void *parameter)
{
    static char path[MAX_PATH];

    if (!parameter)
    {
        rb->splash(HZ * 2, "Play a video from the file browser");
        return PLUGIN_OK;
    }
#if CONFIG_KEYPAD == YP3_PAD
    if (exit_hint(EXIT_HINT_CENTER))
        return PLUGIN_USB_CONNECTED;
#endif
#ifdef VIDEO_ZOOM
    /* what "picture size" was before it had three values */
    if (configfile_get_value(CFG_FILE, "zoom") == 0)
        settings.picture_size = PICTURE_ORIGINAL;
#endif
    configfile_load(CFG_FILE, config, ARRAYLEN(config), CFG_VERSION);
    if (settings.rotation < 0 || settings.rotation > ROTATE_NEVER)
        settings.rotation = ROTATE_CW;
    rb->strlcpy(path, parameter, sizeof(path));
    at_poweroff(switching_off);

    enum plugin_status status = PLUGIN_OK;
    for (;;)
    {
        enum result result = play_file(path);
        if (result == R_USB)
        {
            status = PLUGIN_USB_CONNECTED;
            break;
        }
        if (result == R_HOME)
        {
            status = PLUGIN_GOTO_ROOT;
            break;
        }
        if (result == R_QUIT ||
            (result == R_END && settings.then == THEN_STOP) ||
            !sibling(path, result == R_PREV ? -1 : 1, path, sizeof(path)))
            break;
    }
    save_settings();
    return status;
}
