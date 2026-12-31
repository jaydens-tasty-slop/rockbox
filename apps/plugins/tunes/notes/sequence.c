/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Plays the song's events through the synthesizer at their time, and keeps
 * the number of its voices to what the player can make. */
#include "midi.h"

#define FEWEST_VOICES   8
#define FIRST_VOICES    24
#define MADE_HERE       180             /* percent: sounds made here have
                                         * more room above them */
#define TAIL            3               /* s for the last notes to fade */
#define RELEASING       3               /* the envelope's point from there */
#define ENVELOPE_BITS   20              /* it is 0..255 above these */

static int rate;
static int voice_limit;
static uint32_t tick_number;
static int tempo_index;                 /* the next change */
static uint32_t beat_time;
static uint64_t part_of_frame;          /* left over by the last tick */
static int frames_to_tick;
static int frames_after_end;
static uint64_t frames_made;
static bool muted[MIDI_CHANNELS];

/* The synthesizer has the next few events in its own form, as the only track
 * of a file */
#define WINDOW 128
#define MOST_IDLE_TICKS (1 << 20)       /* the time of more might overflow */
static struct MIDIfile whole_file;
static struct Track track;
static struct Event window[WINDOW];

/* ---- ticks ---- */

static void fill_window(void)
{
    int kept = track.numEvents - track.pos;
    struct event event;

    memmove(window, window + track.pos, kept * sizeof(window[0]));
    while (kept < WINDOW && midi_file_next_event(&event))
        window[kept++] = (struct Event){
            .delta = event.delta, .status = event.status,
            .d1 = event.data1, .d2 = event.data2,
        };
    track.pos = 0;
    track.numEvents = kept;
}

/* true: there were events */
static bool play_tick(void)
{
    unsigned before;

    if (track.pos >= WINDOW / 2)
        fill_window();
    before = track.pos;
    tick();
    tick_number++;
    return track.pos != before;
}

static void follow_tempo(void)
{
    while (tempo_index < midi_song.tempo_count &&
           midi_song.tempos[tempo_index].tick < tick_number)
        beat_time = midi_song.tempos[tempo_index++].beat_time;
}

/* A tick takes beat_time / ticks_a_beat microseconds, seldom whole frames */
static int frames_in_ticks(int64_t count)
{
    uint64_t unit = (uint64_t)midi_song.ticks_a_beat * 1000000;
    int frames;

    follow_tempo();
    part_of_frame += count * beat_time * rate;
    frames = part_of_frame / unit;
    part_of_frame -= frames * unit;
    return frames;
}

static bool is_over(void)
{
    return tick_number > midi_song.ticks + 1;
}

/* ---- voices ---- */

static int envelope(const struct SynthObject *voice)
{
    return MIN(voice->curOffset >> ENVELOPE_BITS, FULL_LEVEL);
}

/* How much of the sound a voice is. One that has just begun counts in
 * full. */
static int importance(const struct SynthObject *voice)
{
    int loudness = MAX(voice->volscale, 1);

    if (voice->ch == DRUM_CHANNEL)
        return loudness * FULL_LEVEL;
    if (voice->curPoint == 0)
        return loudness * FULL_LEVEL;
    if (voice->curPoint >= RELEASING)
        loudness = loudness / 4 + 1;
    return loudness * envelope(voice);
}

static bool is_fading(const struct SynthObject *voice)
{
    return voice->state == STATE_RAMPDOWN;
}

/* It fades within a few frames, so there is no click */
static void drop_quietest(void)
{
    struct SynthObject *quietest = NULL;

    for (int i = 0; i < MOST_VOICES; i++) {
        struct SynthObject *voice = &voices[i];

        if (voice->isUsed && !is_fading(voice) &&
            (!quietest || importance(voice) < importance(quietest)))
            quietest = voice;
    }
    if (!quietest)
        return;
    quietest->state = STATE_RAMPDOWN;
    quietest->decay = 0;
}

static int voices_in_use(void)
{
    int count = 0;

    for (int i = 0; i < MOST_VOICES; i++)
        count += voices[i].isUsed && !is_fading(&voices[i]);
    return count;
}

static void next_tick(void)
{
    if (!play_tick())
        return;                         /* no event, no new voice */
    for (int excess = voices_in_use() - voice_limit; excess > 0; excess--)
        drop_quietest();
}

bool sequence_use_fewer_voices(void)
{
    if (voice_limit <= FEWEST_VOICES)
        return false;
    voice_limit -= voice_limit / 4;
    ui_log("%d voices", voice_limit);
    return true;
}

/* ---- the start, and other places ---- */

static void rewind_song(void)
{
    static struct GWaveform nothing;

    resetControllers();
    /* a note may end that never began */
    for (int i = 0; i < MOST_VOICES; i++) {
        voices[i].wf = &nothing;
        voices[i].state = STATE_ATTACK;
    }
    track.pos = track.numEvents = track.delta = 0;
    track.dataBlock = window;
    midi_file_rewind();
    fill_window();
    tick_number = 0;
    tempo_index = 0;
    beat_time = midi_song.first_beat_time;
    part_of_frame = 0;
    frames_to_tick = 0;
    frames_after_end = 0;
    frames_made = 0;
}

void sequence_start(int new_rate)
{
    rate = sample_rate = new_rate;
    voice_limit = FIRST_VOICES;
    max_voices = MOST_VOICES;
    whole_file.numTracks = 1;
    whole_file.div = 1;
    whole_file.tracks[0] = &track;
    mf = &whole_file;
    memset(muted, 0, sizeof(muted));
    rewind_song();
    midi_file_read_to(PICTURE_TIME);
}

/* Notes that end before the place aren't heard. Those that are held there
 * begin there. */
static void drop_ended_notes(void)
{
    for (int i = 0; i < MOST_VOICES; i++)
        if (voices[i].ch == DRUM_CHANNEL || voices[i].curPoint >= RELEASING)
            voices[i].isUsed = false;
}

/* How many ticks from here nothing happens in, and end before `frames` */
static int64_t idle_ticks(uint64_t frames)
{
    int64_t count = (frames - 1) * midi_song.ticks_a_beat / rate * 1000000 /
                    beat_time;

    count = MIN(count, (int64_t)midi_song.ticks + 1 - tick_number);
    if (track.pos < track.numEvents)
        count = MIN(count, (int64_t)window[track.pos].delta - track.delta - 1);
    if (tempo_index < midi_song.tempo_count)
        count = MIN(count, (int64_t)midi_song.tempos[tempo_index].tick -
                           tick_number);
    return MIN(MAX(count, 0), MOST_IDLE_TICKS);
}

void sequence_seek(long time)
{
    uint64_t wanted = (uint64_t)time * rate / 1000;

    rewind_song();
    while (frames_made < wanted && !is_over()) {
        int64_t idle = idle_ticks(wanted - frames_made);

        track.delta += idle;
        tick_number += idle;
        frames_made += frames_in_ticks(idle);
        if (play_tick())
            drop_ended_notes();
        frames_made += frames_in_ticks(1);
    }
    midi_file_read_to(sequence_time() + PICTURE_TIME);
}

long sequence_time(void)
{
    return frames_made * 1000 / rate;
}

/* ---- sound ---- */

void sequence_mute(int channel, bool is_muted)
{
    muted[channel] = is_muted;
}

/* The synthesizer works out a voice's loudness for the card's sounds. This
 * is what it should be for now. */
static int wanted_loudness(const struct SynthObject *voice)
{
    int program = chPat[voice->ch];
    bool is_drum = voice->ch == DRUM_CHANNEL;

    if (muted[voice->ch])
        return 0;
    if (is_drum ? drum_is_from_card(voice->note)
                : sounds_are_from_card(program))
        return voice->volscale;
    return voice->vol * chVol[voice->ch] / 100 *
           (is_drum ? 100 : instrument_loudness(program)) * MADE_HERE / 100;
}

static int make_sound(int32_t *sound, int frames)
{
    static int16_t loudness[MOST_VOICES];

    for (int i = 0; i < MOST_VOICES; i++) {
        loudness[i] = voices[i].volscale;
        if (voices[i].isUsed)
            voices[i].volscale = MIN(wanted_loudness(&voices[i]), INT16_MAX);
    }
    frames = synthSamples(sound, frames);
    for (int i = 0; i < MOST_VOICES; i++)
        voices[i].volscale = loudness[i];
    return frames;
}

static bool is_silent(void)
{
    return !voices_in_use() || frames_after_end > TAIL * rate;
}

int sequence_render(int32_t *sound, int frames)
{
    int made = 0;

    midi_file_read_to(sequence_time() + PICTURE_TIME);
    while (made < frames) {
        while (frames_to_tick <= 0) {
            if (is_over() && is_silent())
                return made;
            next_tick();
            frames_to_tick += frames_in_ticks(1);
        }
        int part = make_sound(sound + 2 * made,
                              MIN(frames_to_tick, frames - made));

        made += part;
        frames_to_tick -= part;
        frames_made += part;
        if (is_over())
            frames_after_end += part;
    }
    return made;
}

/* A drum's sound has no envelope: it is taken to fade evenly */
static int voice_level(const struct SynthObject *voice)
{
    int shape = envelope(voice);

    if (voice->ch == DRUM_CHANNEL) {
        int length = MAX(voice->wf->numSamples, 1u);
        int left = length - (int)(voice->cp >> FRACTSIZE);

        shape = MAX(left, 0) * FULL_LEVEL / length;
    }
    return voice->vol * chVol[voice->ch] * shape >> 14;
}

int sequence_level(int channel)
{
    int level = 0;

    if (muted[channel])
        return 0;
    for (int i = 0; i < MOST_VOICES; i++)
        if (voices[i].isUsed && voices[i].ch == channel)
            level = MAX(level, voice_level(&voices[i]));
    return MIN(level, FULL_LEVEL);
}
