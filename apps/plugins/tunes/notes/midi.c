/* SPDX-License-Identifier: GPL-2.0-or-later */
/* MIDI Player. */
#include "midi.h"
#define TEXTS_FOR_midi
#include "plugintexts/tunes_english.h"
#include "../common/words.h"
#include "dsp_core.h"

#define SYNTH_DEPTH     22              /* bits of the synthesizer's sound */

enum { OPTION_SOUNDS, OPTION_COUNT };
enum { SOUNDS_CARD, SOUNDS_BUILT_IN };

static uint8_t values[OPTION_COUNT];
static int rate;
static bool loops, is_open;
static int channel_count;
static uint8_t midi_channels[MIDI_CHANNELS];    /* of the strip's */
static struct dsp_config *dsp;

/* ---- options ---- */

static const ui_text_id sound_names[] = { TUNES_CARD_FIRST, TUNES_BUILT_IN };

static const struct format_option option_table[OPTION_COUNT] = {
    [OPTION_SOUNDS] = { TUNES_SOUNDS, sound_names, 2 },
};
static const uint8_t option_defaults[OPTION_COUNT];

static bool apply_options(const uint8_t *new_values)
{
    bool changed = memcmp(values, new_values, sizeof(values)) != 0;

    memcpy(values, new_values, sizeof(values));
    return changed && is_open;
}

/* ---- the song ---- */

int midi_strip_channel(int midi_channel)
{
    for (int i = 0; i < channel_count; i++)
        if (midi_channels[i] == midi_channel)
            return i;
    return -1;
}

static void list_channels(void)
{
    channel_count = 0;
    for (int i = 0; i < MIDI_CHANNELS; i++)
        if (midi_song.channels_used & 1 << i)
            midi_channels[channel_count++] = i;
}

static void describe(const char *path, struct song *song)
{
    rb->strlcpy(song->title, midi_song.title, sizeof(song->title));
    if (!song->title[0])
        path_title(song->title, sizeof(song->title), path);
    rb->snprintf(song->kind, sizeof(song->kind), "%d notes",
                 midi_song.note_count);
    song->length = midi_song.length;
    song->channels = channel_count;
}

/* The sound goes through the player's equalizer and other effects */
static void start_effects(void)
{
    dsp = rb->dsp_get_config(CODEC_IDX_AUDIO);
    rb->dsp_configure(dsp, DSP_RESET, 0);
    rb->dsp_configure(dsp, DSP_FLUSH, 0);
    rb->dsp_configure(dsp, DSP_SET_OUT_FREQUENCY, rate);
    rb->dsp_configure(dsp, DSP_SET_SAMPLE_DEPTH, SYNTH_DEPTH);
    rb->dsp_configure(dsp, DSP_SET_FREQUENCY, rate);
    rb->dsp_configure(dsp, DSP_SET_STEREO_MODE, STEREO_INTERLEAVED);
}

static ui_text_id open_song(const char *path, struct song *song)
{
    ui_text_id problem;

    memory_empty();
    problem = midi_file_read(path);
    if (!problem && !sounds_load(values[OPTION_SOUNDS] == SOUNDS_CARD))
        problem = TUNES_TOO_LARGE;
    if (problem)
        return problem;
    list_channels();
    sequence_start(rate);
    start_effects();
    describe(path, song);
    ui_log("%d notes, %d bytes left", midi_song.note_count,
           (int)memory_left());
    is_open = true;
    return 0;
}

static void close_song(void)
{
    is_open = false;
}

static bool start(void *memory, size_t size, int new_rate)
{
    memory_start(memory, size);
    rate = new_rate;
    return true;
}

static void stop(void)
{
}

/* ---- sound ---- */

/* Returns the frames written */
static int apply_effects(int32_t *made, int frames, int16_t *sound, int room)
{
    struct dsp_buffer source = {
        .remcount = frames, .pin = { &made[0], &made[1] }, .proc_mask = 0,
    };
    struct dsp_buffer result = {
        .remcount = 0, .p16out = sound, .bufcount = room,
    };

    rb->dsp_process(dsp, &source, &result, false);
    return result.remcount;
}

static int render(int16_t *sound, int frames)
{
    static int32_t made[2 * MAX_SAMPLES];
    int done = 0;

    while (done < frames) {
        int part = sequence_render(made, MIN(frames - done, MAX_SAMPLES));

        if (part > 0)
            done += apply_effects(made, part, sound + 2 * done,
                                  frames - done);
        else if (loops)
            sequence_seek(0);
        else
            break;
    }
    return done;
}

static void set_loop(bool song_loops)
{
    loops = song_loops;
}

static void observe(struct moment *moment)
{
    moment->time = sequence_time();
    for (int i = 0; i < channel_count; i++)
        moment->levels[i] = sequence_level(midi_channels[i]);
}

static void mute(int channel, bool muted)
{
    sequence_mute(midi_channels[channel], muted);
}

/* ---- the screens ---- */

static void channel_name(int channel, char *name, size_t size)
{
    int number = midi_channels[channel];

    rb->strlcpy(name, number == DRUM_CHANNEL ? ui_tr(TUNES_DRUMS)
                : instrument_name(midi_song.programs[number]), size);
}

static void channel_detail(int channel, char *name, size_t size)
{
    int number = midi_channels[channel];

    rb->strlcpy(name, number == DRUM_CHANNEL ? ui_tr(TUNES_DRUMS)
                : program_name(midi_song.programs[number]), size);
}

static bool notes_moved(const struct moment *before,
                        const struct moment *now)
{
    return before->time != now->time;
}

static bool write_song(char *text, size_t size)
{
    rb->strlcpy(text, midi_song.text, size);
    if (text[0])
        add_text(text, size, "\n");
    add_counts(text, size, TUNES_NOTES_ON_CHANNELS,
               TUNES_NOTES, midi_song.note_count,
               TUNES_CHANNELS, channel_count);
    return true;
}

static bool write_words(char *text, size_t size)
{
    rb->strlcpy(text, midi_song.words, size);
    return text[0] != '\0';
}

static int count_card_drums(int *drums)
{
    int from_card = 0;

    *drums = 0;
    for (int key = 0; key < MIDI_KEYS; key++) {
        *drums += midi_song.drum_keys[key];
        from_card += drum_is_from_card(key);
    }
    return from_card;
}

/* Which sounds each instrument is played with */
static bool write_sounds(char *text, size_t size)
{
    int drums, card_drums = count_card_drums(&drums);
    char line[128];

    text[0] = '\0';
    for (int i = 0; i < MIDI_PROGRAMS; i++) {
        if (!midi_song.program_keys[i])
            continue;
        ui_format(line, sizeof(line), ui_tr(sounds_are_from_card(i)
                                            ? TUNES_FROM_CARD
                                            : TUNES_MADE_HERE),
                  program_name(i), instrument_name(i));
        add_text(text, size, "%s\n", line);
    }
    if (drums) {
        ui_format(line, sizeof(line),
                  ui_tr(card_drums == 0 ? TUNES_DRUMS_BUILT_IN :
                        card_drums == drums ? TUNES_FROM_CARD
                                            : TUNES_DRUMS_BOTH),
                  ui_tr(TUNES_DRUMS));
        add_text(text, size, "%s\n", line);
    }
    if (!sounds_card_has_set())
        add_text(text, size, "\n%s", ui_tr(TUNES_PATCH_SET));
    return true;
}

static const struct text_page pages[] = {
    { TUNES_PAGE_SONG, write_song },
    { TUNES_SOUNDS, write_sounds },
    { TUNES_PAGE_WORDS, write_words },
};

static const char *const extensions[] = { "mid", "midi", "rmi", NULL };

enum plugin_status plugin_start(const void *parameter)
{
    static const struct format format = {
        .name = "MIDI Player", .title = TUNES_MIDI_NAME,
        .choose_file = TUNES_CHOOSE_MIDI,
        .about = TUNES_FIRST_OWN + MIDI_PROGRAMS,
        .settings_file = PLUGIN_DATA_DIR "/midi_player.dat",
        .extensions = extensions,
        .options = option_table, .option_count = OPTION_COUNT,
        .option_defaults = option_defaults, .apply_options = apply_options,
        .start = start, .stop = stop, .open = open_song, .close = close_song,
        .render = render, .observe = observe, .seek = sequence_seek,
        .set_loop = set_loop, .mute = mute,
        .use_less = sequence_use_fewer_voices,
        .channel_name = channel_name, .channel_detail = channel_detail,
        .cell_sample = "Strings", .draw_view = falling_draw,
        .view_changed = notes_moved,
        .pages = pages, .page_count = ARRAYLEN(pages),
    };

    return tunes_run(&format, &tunes_texts, parameter);
}
