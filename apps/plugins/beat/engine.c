/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "engine.h"

/* The mixer adds this channel to the music; voice has its own. A key click
 * can take it for a moment: engine_poll() takes it back. */
#ifndef HAVE_HARDWARE_BEEP
#define CHANNEL         PCM_MIXER_CHAN_BEEP
#else
#define CHANNEL         PCM_MIXER_CHAN_VOICE
#endif

#define CHUNK_FRAMES    256
#define FRAME_BYTES     (2 * (int)sizeof(int16_t))
#define FRACTION_BITS   16      /* times are in 1/65536ths of a frame */
#define REMEMBERED      16      /* beats: more than fit in the time from here
                                 * to the ear, also over Bluetooth */
#define PICTURE_MS      15      /* from working a picture out to seeing it */
#define FIRST_TAP_MS    2250    /* to wait for the second */
/* A tap this soon after a beat (percent of it) means that beat */
#define TAP_LATE_PERCENT 35

struct sequence engine_sequence;

static unsigned rate;                   /* frames a second */
static int16_t chunk[CHUNK_FRAMES * 2];
static bool running;
static bool ended;                      /* no beats after the present one */
static volatile bool finished;          /* and that one is over */
static long filled_tick;                /* when the output last asked */
static enum click_sound sound;
static int loudness;                    /* 0..FULL_GAIN */

/* Times, in fractions of frames since the start */
static int64_t filled;                  /* the stream is rendered to here */
static int64_t next_note, next_beat;

struct played { struct beat beat; int64_t start; };
static struct played played[REMEMBERED];
static unsigned beats_played;           /* the last one is number this - 1 */
static int note;                        /* the next of the beat's division */
static bool beat_was_tapped;            /* the last one */

void engine_lock(void)
{
    rb->pcm_play_lock();
}

void engine_unlock(void)
{
    rb->pcm_play_unlock();
}

static struct played *last_played(void)
{
    return &played[(beats_played - 1) % REMEMBERED];
}

static int64_t frames_in(int milliseconds)
{
    return ((int64_t)rate * milliseconds / 1000) << FRACTION_BITS;
}

/* ---- filling the stream (in the sound output's interrupt) ---- */

static void schedule_note(void)
{
    const struct played *played_last = last_played();
    const struct beat *beat = &played_last->beat;

    if (note < division_count(beat->division))
        next_note = played_last->start +
                    beat->length * division_offset(beat->division, note) / 12;
    else
        next_note = next_beat;
}

static void start_click(enum click_kind kind, const struct beat *beat)
{
    if (beat->strength != BEAT_SILENT)
        click_start(kind, loudness * beat->gain / FULL_GAIN);
}

/* The beat at the head of the sequence starts at `start` */
static void begin_beat(int64_t start)
{
    struct beat beat = sequence_beat(&engine_sequence, rate);

    beats_played++;
    *last_played() = (struct played){ beat, start };
    start_click(beat.strength == BEAT_ACCENT ? CLICK_ACCENT : CLICK_NORMAL,
                &beat);
    next_beat = start + beat.length;
    note = 1;
    schedule_note();
    beat_was_tapped = false;
    ended = !sequence_advance(&engine_sequence);
}

static void begin_note(void)
{
    const struct beat *beat = &last_played()->beat;

    if (note < division_count(beat->division)) {
        start_click(CLICK_DIVISION, beat);
        note++;
        schedule_note();
    } else if (ended) {
        finished = true;
        next_note = INT64_MAX / 2;
    } else
        begin_beat(next_beat);
}

static void render(int16_t *frames, int count)
{
    while (count > 0) {
        /* a note starts at the frame nearest to its time */
        int64_t wait = (next_note - filled + (1 << (FRACTION_BITS - 1))) >>
                       FRACTION_BITS;
        if (wait <= 0) {
            begin_note();
            continue;
        }
        int now = MIN(wait, count);
        click_render(frames, now);
        frames += 2 * now;
        count -= now;
        filled += (int64_t)now << FRACTION_BITS;
    }
}

static void get_more(const void **start, size_t *size)
{
    filled_tick = *rb->current_tick;
    if (finished)
        return;                         /* gives nothing: the channel stops */
    render(chunk, CHUNK_FRAMES);
    *start = chunk;
    *size = CHUNK_FRAMES * FRAME_BYTES;
}

static int64_t at_new_rate(int64_t time, unsigned new_rate)
{
    int64_t seconds = time / rate;

    return seconds * new_rate + (time - seconds * rate) * new_rate / rate;
}

/* Music at another sample rate has begun: all times are in frames, so change
 * them to the new ones */
static void rate_changed(uint32_t new_rate)
{
    if (new_rate == rate || new_rate == 0)
        return;
    for (int i = 0; i < REMEMBERED; i++) {
        played[i].start = at_new_rate(played[i].start, new_rate);
        played[i].beat.length = at_new_rate(played[i].beat.length, new_rate);
    }
    filled = at_new_rate(filled, new_rate);
    next_beat = at_new_rate(next_beat, new_rate);
    if (!finished)
        next_note = at_new_rate(next_note, new_rate);
    rate = new_rate;
    click_prepare(sound, rate);
}

/* ---- starting and stopping ---- */

static void open_channel(void)
{
    static const struct mixer_play_cbs callbacks = {
        .get_more = get_more, .sampr_changed = rate_changed,
    };

    rb->mixer_channel_set_amplitude(CHANNEL, MIX_AMP_UNITY);
    rb->mixer_channel_play_data(CHANNEL, &callbacks, NULL, 0);
}

static void reset_times(void)
{
    static const struct played nothing = {
        .beat = { .strength = BEAT_SILENT, .division = DIVISION_NONE },
    };

    rate = rb->mixer_get_frequency();
    click_prepare(sound, rate);
    click_start(CLICK_NORMAL, 0);
    beats_played = 0;
    *last_played() = nothing;
    note = 1;
    ended = finished = false;
    filled = 0;
    /* a moment for the output to start before the first beat */
    next_beat = next_note = frames_in(20);
}

void engine_play(void)
{
    if (running)
        return;
    rb->mixer_channel_stop(CHANNEL);
    reset_times();
    running = true;
    open_channel();
}

void engine_stop(void)
{
    if (!running)
        return;
    running = false;
    rb->mixer_channel_stop(CHANNEL);
}

bool engine_running(void)
{
    return running;
}

/* Something else had the channel. Go on where the beat would be by now;
 * nothing is heard of what was missed. */
static void take_channel_back(void)
{
    int missed_ticks = *rb->current_tick - filled_tick;
    int64_t now = filled + frames_in(missed_ticks * (1000 / HZ));

    while (!finished && next_note < now)
        begin_note();
    click_start(CLICK_NORMAL, 0);
    filled = now;
    open_channel();
}

bool engine_poll(void)
{
    if (!running ||
        rb->mixer_channel_status(CHANNEL) != CHANNEL_STOPPED)
        return true;
    if (!finished) {
        take_channel_back();
        return true;
    }
    running = false;
    return false;
}

/* ---- changes while it runs ---- */

/* The present beat is stretched to the new tempo around this moment: as much
 * of it is gone as before, so neither sound nor picture jumps */
static void stretch_beat(void)
{
    struct played *present = last_played();
    struct sequence sequence = engine_sequence;

    sequence.at = present->beat.at;
    struct beat stretched = sequence_beat(&sequence, rate);

    /* how much is gone, in 1/65536ths: whole times would not fit 64 bits
     * multiplied */
    int64_t gone = ((filled - present->start) << 8) /
                   (present->beat.length >> 8);
    present->start = filled - (gone * (stretched.length >> 8) >> 8);
    present->beat.length = stretched.length;
    present->beat.tempo = stretched.tempo;
    next_beat = present->start + stretched.length;
    schedule_note();
}

void engine_set_tempo(int tempo)
{
    engine_lock();
    engine_sequence.tempo = tempo;
    if (running && beats_played > 0 && !finished)
        stretch_beat();
    engine_unlock();
}

/* The click came a little before the tap: that beat was heard, and only the
 * time is set right */
static bool tap_means_last_beat(void)
{
    const struct played *last = last_played();

    return beats_played > 0 && !beat_was_tapped &&
           filled - last->start <
           last->beat.length * TAP_LATE_PERCENT / 100;
}

void engine_tap(bool first)
{
    engine_play();
    engine_lock();
    if (first) {
        engine_sequence.at = (struct position){ 0 };
        begin_beat(filled);
        next_beat = filled + frames_in(FIRST_TAP_MS);
    } else if (tap_means_last_beat()) {
        last_played()->start = filled;
        next_beat = filled + last_played()->beat.length;
    } else
        begin_beat(filled);
    beat_was_tapped = true;
    schedule_note();
    engine_unlock();
}

void engine_set_sound(enum click_sound new_sound, int percent)
{
    engine_lock();
    sound = new_sound;
    loudness = FULL_GAIN * percent / 100;
    if (running)
        click_prepare(sound, rate);
    engine_unlock();
}

static void get_single_click(const void **start, size_t *size)
{
    if (filled >= frames_in(700))
        return;                         /* the longest has died away */
    click_render(chunk, CHUNK_FRAMES);
    filled += (int64_t)CHUNK_FRAMES << FRACTION_BITS;
    *start = chunk;
    *size = CHUNK_FRAMES * FRAME_BYTES;
}

void engine_try_sound(void)
{
    static const struct mixer_play_cbs callbacks = {
        .get_more = get_single_click,
    };

    if (running)
        return;
    rb->mixer_channel_stop(CHANNEL);
    reset_times();
    click_start(CLICK_ACCENT, loudness);
    rb->mixer_channel_set_amplitude(CHANNEL, MIX_AMP_UNITY);
    rb->mixer_channel_play_data(CHANNEL, &callbacks, NULL, 0);
}

/* ---- where the ear is ---- */

/* The mixer has taken all but the bytes waiting, and is playing the frame it
 * took before; Bluetooth headphones are later still */
static int64_t heard_time(void)
{
    int waiting = rb->mixer_channel_get_bytes_waiting(CHANNEL) / FRAME_BYTES;
    int late = MIX_FRAME_SAMPLES / 2 - (int)rate * PICTURE_MS / 1000;

#ifdef HAVE_BLUETOOTH
    late += (int)rate / 1000 * rb->pcm_sink_latency_ms();
#endif
    return filled - (int64_t)(waiting + late) * (1 << FRACTION_BITS);
}

/* The last beat that began before a time; NULL: none that is remembered */
static const struct played *beat_at(int64_t time)
{
    unsigned count = MIN(beats_played, REMEMBERED);

    for (unsigned i = 1; i <= count; i++) {
        const struct played *candidate =
            &played[(beats_played - i) % REMEMBERED];
        if (candidate->start <= time)
            return candidate;
    }
    return NULL;
}

bool engine_heard(struct heard *heard)
{
    if (!running)
        return false;
    engine_lock();
    int64_t time = heard_time();
    const struct played *present = beat_at(time);
    if (present) {
        const struct beat *beat = &present->beat;
        int64_t phase = (time - present->start) * PHASE_ONE / beat->length;
        *heard = (struct heard){
            .beat = *beat,
            .phase = MIN(phase, PHASE_ONE),
            .milliseconds = (beat->length >> FRACTION_BITS) * 1000 / rate,
        };
    }
    engine_unlock();
    return present != NULL;
}
