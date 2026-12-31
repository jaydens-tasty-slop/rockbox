/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the shared screens and the sound's thread need to know of a kind of
 * music file. There are two: MIDI files (notes/) and modules (modules/).
 *
 * Every function runs with nothing else of the format running: the sound's
 * thread only gives way between two calls of render(). */
#ifndef TUNES_FORMAT_H
#define TUNES_FORMAT_H

#include "plugin.h"
#include "lib/ui/ui.h"
#include "lang.h"
#include "plugintexts/tunes.h"

#define MAX_CHANNELS    64
#define FULL_LEVEL      255
#define TITLE_SIZE      64

/* What a listener hears at one time. The format fills it in as it makes the
 * sound, and the screens show it when that sound is heard. */
struct moment {
    long time;                          /* ms from the song's start */
    int position, row;                  /* modules only */
    uint8_t levels[MAX_CHANNELS];       /* 0..FULL_LEVEL */
};

/* The channels side by side: a level and a name each. There may be more than
 * fit; `first` is the leftmost of the `visible` ones. */
struct channel_strip {
    struct rect area;
    int touch_height;                   /* the view below may belong to it */
    int first, visible;
};

struct song {
    char title[TITLE_SIZE];
    char kind[48];                      /* "4 channels, ProTracker" */
    long length;                        /* ms; 0: not known */
    int channels;
};

/* A page of text about the song: its samples, a message... */
struct text_page {
    ui_text_id name;
    /* Lines separated by '\n'; false: the song has none */
    bool (*write)(char *text, size_t size);
};

struct format_option {
    ui_text_id name;
    const ui_text_id *values;
    int count;
};

struct format {
    const char *name;                   /* the app's in the dev log */
    ui_text_id title, about;
    ui_text_id choose_file;             /* says which files it plays */
    const char *settings_file;
    const char *const *extensions;      /* the last is NULL */

    const struct format_option *options;
    int option_count;
    const uint8_t *option_defaults;
    /* The values the old plugin saved; optional */
    void (*import_options)(uint8_t *values);
    /* May be called with a song or without. true: the song must be opened
     * again for it to be heard. */
    bool (*apply_options)(const uint8_t *values);

    /* All memory there is and the frames a second that render() makes, once,
     * before anything else */
    bool (*start)(void *memory, size_t size, int rate);
    void (*stop)(void);
    /* 0, or the text that says why the file can't be played */
    ui_text_id (*open)(const char *path, struct song *song);
    void (*close)(void);

    /* Make `frames` frames of 16-bit stereo sound. Fewer: the song ended. */
    int (*render)(int16_t *sound, int frames);
    void (*observe)(struct moment *moment);     /* what render() makes next */
    void (*seek)(long time);
    /* The song starts over by itself instead of ending */
    void (*set_loop)(bool loops);
    void (*mute)(int channel, bool muted);
    /* The sound can't keep up: do with less. false: nothing is left to
     * leave out. */
    bool (*use_less)(void);
    /* true once: less needs the song to be opened again. Optional. */
    bool (*wants_reopening)(void);

    /* "Bass" or "3"; what a cell of the channel strip has room for */
    void (*channel_name)(int channel, char *name, size_t size);
    /* The same in full, for the list of channels */
    void (*channel_detail)(int channel, char *name, size_t size);

    /* The picture that moves with the music, above the channel strip or, with
     * strip_on_top, below it */
    bool strip_on_top;
    bool muted_says_off;                /* in place of the cell's name */
    const char *cell_sample;            /* text that a cell has room for */
    const char *indent_sample;          /* and what is left of the first */
    void (*draw_view)(struct rect area, const struct channel_strip *strip,
                      const struct moment *moment);
    /* Does the picture change from one moment to the other? */
    bool (*view_changed)(const struct moment *before,
                         const struct moment *now);

    const struct text_page *pages;
    int page_count;
};

/* The app: plugin_start() of both plugins, with their texts in English */
enum plugin_status tunes_run(const struct format *format,
                             const struct ui_text_table *texts,
                             const char *path);

#endif
