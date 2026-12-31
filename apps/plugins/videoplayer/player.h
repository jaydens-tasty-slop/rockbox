/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: what its parts share. Playback goes on in one place
 * (playback.c), driven by the loop (play.c), the keys (keys.c, touch.c) and
 * the menu (menu.c).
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
#ifndef PLAYER_H
#define PLAYER_H

#include "plugin.h"
#include "demux.h"
#include "video.h"
#include "osd.h"

/* ---- videoplayer.c: settings, memory ---- */

enum then { THEN_STOP, THEN_NEXT };

struct settings {
    int rotation;
    /* ms the sound plays after its picture, by output: the player's own,
     * Bluetooth (on top of the latency the sink reports) */
    int audio_delay[2];
    int then;
    bool captions;
#ifdef VIDEO_ZOOM
    int picture_size;
#endif
};
extern struct settings settings;

#define DELAY_MAX       500     /* ms, either way */

/* The most that player_alloc() (videoplayer.h) can still give at once */
size_t largest_free(void);
/* The name of a track's codec, for messages */
const char *codec_name(const struct track *track);

/* The choice (0 .. count - 1) after this one, or before it (direction -1),
 * round and round */
static inline int step_choice(int choice, int direction, int count)
{
    return (choice + direction + count) % count;
}

/* Where a key or a menu row leads */
enum result {
    R_CONTINUE, /* on as before: the video plays, the menu stays */
    R_PLAY,
    R_START,    /* from the start */
    R_END,      /* played to the end (or could not go on) */
    R_NEXT, R_PREV,
    R_QUIT, R_USB,
    R_HOME,     /* out to the main menu */
};

/* ---- playback.c: the clock, pictures, seeking ---- */

#define SEEK_DELAY      (HZ * 2 / 5)    /* seek once the taps rest */

extern struct movie movie;
extern struct stream video_stream, audio_stream;
extern char video_title[64];
extern uint8_t *video_buffer;
extern uint32_t video_buffer_size;

struct playback {
    uint32_t pos;               /* the picture on screen */
    uint32_t frame_ms;
    bool pending;               /* a decoded picture waits in the frame
                                   buffer */
    uint32_t pending_ms;
    bool video_end;
    bool fed_end;               /* MPEG: the end has been fed */
    uint32_t feed_ms;           /* the next piece's time */
    bool need_time;             /* the next packet's time goes with it */
    bool paused;
    int late_run;               /* pictures dropped in a row */
    bool osd_drawn;             /* the frame buffer holds the OSD too */
#ifdef VIDEO_KEEP_BARS
    bool bars_kept;             /* the picture was drawn between the bars */
#endif
    /* the clock without audio: tick_ms at tick_base */
    bool audio_clock;
    uint32_t tick_ms;
    long tick_base;
    /* taps: a seek waiting for them to rest */
    bool seeking;
    uint32_t seek_ms;
    uint32_t seek_from;         /* where the taps started */
    long seek_tick;
    /* holds: scanning */
    int scan_dir;
    uint32_t scan_ms;
    long scan_start, scan_tick, scan_next;
    uint32_t stop_ms;           /* where the user stopped; 0 at the end */
    uint32_t shown, dropped, bad;
};
extern struct playback playback;

/* How late the output plays what the mixer takes */
int sink_latency_ms(void);
/* The setting for the output there is now */
int *delay_now(void);
uint32_t clock_ms(void);
void boost(bool on);
void set_paused(bool paused);
/* Pause or play, with the pop that says which */
void pause_to(bool paused);

/* Decode the next picture to show, ahead of its time */
void next_picture(void);
/* The decoded picture onto the screen */
void present(void);
/* The picture on screen again, with the OSD as it is now */
void refresh(void);
/* What changed on the OSD shows at once; playing, the next picture has it */
void refresh_if_paused(void);

/* Play (again) from ms: every stream there, the picture at ms on screen.
 * Returns false if the video can't go on. */
bool restart_at(uint32_t ms);
/* A time within the video */
uint32_t clamp_ms(int64_t ms);
/* Aim a seek at ms, or a step on (direction 1) or back (-1) from the one
 * aimed: it goes SEEK_DELAY after playback.seek_tick */
void seek_to(uint32_t ms);
void seek_tap(int direction);
void scan_start(int direction);
void scan_step(void);
bool scan_end(void);

/* ---- tracks.c: which sound and captions play ---- */

extern int audio_track;         /* the one playing, -1: none */

/* The sound: the default track, else the first that plays */
void setup_audio(void);
void label_captions(int choice, char *buf, size_t size);
void label_audio(char *buf, size_t size);
bool has_audio_choice(void);
int next_captions(int direction);
bool next_audio(int direction);

/* ---- keys.c ---- */

enum key {
    K_NONE, K_UP, K_RIGHT, K_DOWN, K_LEFT, K_SELECT,
    K_MENU, K_BARS, K_CAPTIONS, K_AUDIO, K_PREV, K_NEXT, K_INFO, K_QUIT,
    K_VOL_UP, K_VOL_DOWN,
    K_BACK,     /* a menu closes, else the video quits */
    K_HOME,     /* out to the main menu */
};

enum key_event { EV_NONE, EV_PRESS, EV_REPEAT, EV_HOLD, EV_TAP, EV_RELEASE };

/* A key and what was done with it */
struct key_press {
    enum key key;
    enum key_event event;
};

enum key key_of(long button);
enum key_event event_of(long button);
/* The rest of this button's press does nothing more */
void ignore_rest_of(long button);
/* Play or Pause of a headset or a keyboard */
bool is_play_key(long button);
/* The core's handling of an event, but not of the play keys */
long default_event(long button);
/* Wait for a button with the OSD kept moving */
long wait_button(void (*draw)(void));

/* ---- touch.c ---- */

#ifdef HAVE_TOUCHSCREEN
/* Point mode for the whole of the playback, menus and all */
void touch_mode(bool point);
/* A finger's state forgotten */
void touch_reset(void);
/* A finger's event on the picture, as the key it comes to */
struct key_press touch_event(long button);

/* What a finger did on a card */
enum card_touch {
    CT_NONE,
    CT_ROW,         /* tapped item *row (*left: in its left quarter) */
    CT_CLOSE,       /* tapped off the card, or swiped back */
    CT_HOME,
};

enum card_touch card_touch(long button, int *row, bool *left);
#else
static inline void touch_reset(void) { }
static inline void touch_mode(bool point) { (void)point; }
#endif

/* ---- menu.c ---- */

/* The menu; R_CONTINUE when it is closed without a choice */
enum result menu(const char *path);
/* The file's card, until a key or a tap */
enum result file_info(const char *path);

/* ---- play.c ---- */

/* Plays the video from start (ms) on until something leads elsewhere */
enum result play(uint32_t start, const char *path);

/* ---- resume.c ---- */

/* Where the video at path goes on (ms), 0: nowhere */
uint32_t resume_get(const char *path);
/* Put path's point (ms, 0 for none) first; buf holds the others meanwhile */
void resume_set(const char *path, uint32_t ms, char *buf, size_t size);

#endif /* PLAYER_H */
