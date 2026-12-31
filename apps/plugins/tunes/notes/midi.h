/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The parts of the MIDI player; its synthesizer is in apps/plugins/midi. */
#ifndef TUNES_MIDI_H
#define TUNES_MIDI_H

#include "../common/format.h"
#include "../../midi/midiutil.h"
#include "../../midi/guspat.h"
#include "../../midi/synth.h"
#include "../../midi/sequencer.h"

#define MIDI_CHANNELS   16
#define DRUM_CHANNEL    9
#define MIDI_KEYS       128
#define KEYS_IN_GROUP   4
#define MIDI_PROGRAMS   128
#define MOST_VOICES     48              /* the synthesizer's */

/* ---- support.c: memory, from both ends of what there is ---- */

void memory_start(void *memory, size_t size);
void memory_empty(void);
void *memory_take(size_t size);         /* NULL: none left */
size_t memory_left(void);
/* Give back all that was taken since memory_mark() */
void *memory_mark(void);
void memory_back_to(void *mark);
void *memory_take_end(size_t size);     /* at the far end */

/* ---- midi_file.c: a file made ready to play ---- */

struct note {
    uint32_t start;                     /* ms */
    uint16_t length;                    /* ms; one still held has the most */
    uint8_t key, channel;               /* channel: the MIDI one */
};

/* One for the synthesizer; its own struct Event is twice the size */
struct event {
    uint32_t delta;                     /* ticks since the one before */
    uint8_t status, data1, data2;
};

struct tempo_change { uint32_t tick, beat_time; };      /* us */

#define TEXT_BYTES  2048
#define WORDS_BYTES 6144

struct midi_song {
    int note_count;
    const struct tempo_change *tempos;
    int tempo_count;
    int ticks_a_beat;
    uint32_t first_beat_time;           /* us, before any change */
    uint32_t ticks;
    long length;                        /* ms */
    char title[TITLE_SIZE];
    char text[TEXT_BYTES];              /* names, authors, remarks */
    char words[WORDS_BYTES];            /* what is sung */
    uint8_t programs[MIDI_CHANNELS];    /* the first of each channel */
    uint16_t channels_used;             /* a bit for each with notes */
    int lowest_key, highest_key;        /* without the drums */
    /* Which sounds are needed: a bit for every group of keys of each program,
     * and the drums */
    uint32_t program_keys[MIDI_PROGRAMS];
    bool drum_keys[MIDI_KEYS];
};

extern struct midi_song midi_song;

/* 0, or the text that says why not. The file stays in memory. */
ui_text_id midi_file_read(const char *path);
/* Its events, from the beginning: those of all tracks in the order of time.
 * false: there are no more. */
void midi_file_rewind(void);
bool midi_file_next_event(struct event *event);
/* Reads on until all notes that start before this time (ms) are known */
void midi_file_read_to(long time);
/* The notes that are known now are numbered in the order they start, from the
 * first that isn't forgotten yet to the last that is read */
int midi_file_first_note(void);
int midi_file_notes_read(void);
const struct note *midi_file_note(int number);

/* ---- sequence.c: its events at their time ---- */

void sequence_start(int rate);          /* from the beginning */
void sequence_seek(long time);
/* Sound as the synthesizer makes it, left and right in turn. Fewer frames:
 * the song and its last notes are over. */
int sequence_render(int32_t *sound, int frames);
long sequence_time(void);               /* ms */
void sequence_mute(int channel, bool muted);
int sequence_level(int channel);        /* 0..FULL_LEVEL */
bool sequence_use_fewer_voices(void);

/* ---- sounds.c: which sounds are used ---- */

/* The sounds the song needs, from the card's patch set if `use_card` and it
 * has them, else made here. false: no memory. */
bool sounds_load(bool use_card);
bool sounds_are_from_card(int program);
bool drum_is_from_card(int key);
bool sounds_card_has_set(void);

/* ---- instruments.c, drums.c: sounds made here ---- */

const char *instrument_name(int program);       /* "Piano" */
const char *program_name(int program);          /* "Grand piano" */
/* How loud the program is to be, percent */
int instrument_loudness(int program);
/* All programs that the song uses and that have no sound yet, with fewer
 * or shorter waves the higher `thrift` is. false: no memory. */
#define MOST_THRIFT 6
bool instruments_make(int thrift);
bool drums_make(int thrift);
/* As long as this is true they only take the memory, which tells at once
 * whether there is enough: making a megabyte of waves takes seconds */
extern bool sounds_are_only_measured;

/* ---- waves.c: what they are made of ---- */

#define WAVE_RATE   22050               /* frames a second */
#define WAVE_BLOCK  64                  /* frames made in one go */
#define WAVE_PAD    32                  /* read past a loop's end */

void waves_start(void);
/* A sine from a table: a full turn is 2^32, the result +-32767 */
int wave_sine(uint32_t phase);
/* White noise, +-32767, the same every time */
int wave_noise(void);
/* What is left of 65536 after a block of a sound that halves in so many
 * milliseconds; 0: it doesn't fade */
int wave_fade(int half_time);
/* `size` frames of a sound at a frequency (mHz), with room for the
 * padding. NULL: no memory. */
struct GWaveform *wave_new(int size, int frequency);
/* A sound of up to so many waves, none of them there yet. NULL: no memory. */
struct GPatch *patch_new(int waves);
void wave_store(struct GWaveform *wave, int at, const int32_t *block,
                int count);

/* ---- falling.c: the picture ---- */

#define PICTURE_TIME    2600            /* ms from its top to the keyboard */

void falling_draw(struct rect area, const struct channel_strip *strip,
                  const struct moment *moment);

/* The channel's place in the strip, or -1 */
int midi_strip_channel(int midi_channel);

#endif
