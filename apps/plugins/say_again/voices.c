/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "voices.h"
#include "fixedpoint.h"
#include "lib/ui/ui_numbers.h"

#define FRACTION_BITS   12      /* of positions in the recording */
#define GRAIN_MS        12      /* half of a grain */
#define WOBBLE_HERTZ    5

/* Percent of what was said, unless it says otherwise */
struct voice_design {
    unsigned char speed;
    unsigned char hum_hertz;    /* one tone for all, as robots have it; 0: no */
    unsigned char wobble;       /* how far the pitch goes up and down */
    bool backwards;
    struct {
        unsigned char pitch;    /* 0: nobody */
        unsigned char loudness;
        unsigned short delay;   /* ms after the first */
    } speakers[MAX_SPEAKERS];
};

static const struct voice_design designs[VOICE_MIXED] = {
    [VOICE_SQUEAKY] = { .speed = 122, .speakers = { { 168, 100, 0 } } },
    [VOICE_GIANT] = { .speed = 86, .speakers = { { 62, 100, 0 } } },
    [VOICE_ROBOT] = { .speed = 100, .hum_hertz = 105,
                      .speakers = { { 108, 100, 0 } } },
    [VOICE_WOBBLY] = { .speed = 92, .wobble = 24,
                       .speakers = { { 135, 100, 0 } } },
    [VOICE_REVERSE] = { .speed = 105, .backwards = true,
                        .speakers = { { 140, 100, 0 } } },
    [VOICE_CAVE] = { .speed = 95, .speakers = {
        { 88, 75, 0 }, { 88, 40, 240 }, { 88, 22, 480 } } },
    [VOICE_TRIO] = { .speed = 108, .speakers = {
        { 126, 48, 0 }, { 159, 48, 25 }, { 200, 42, 50 } } },
};

enum voice voice_for_phrase(enum voice voice)
{
    return voice == VOICE_MIXED ? (enum voice)(rb->rand() % VOICE_MIXED)
                                : voice;
}

/* ---- the recording ---- */

static inline int sample_at(const struct speech *speech, int index)
{
    const struct recording *recording = &speech->recording;

    if (index < 0 || index >= recording->count)
        return 0;
    if (speech->voice->backwards)
        index = recording->count - 1 - index;
    return recording->samples[index];
}

/* Between two samples */
static inline int read_grain(const struct speech *speech, struct grain *grain)
{
    int index = grain->position >> FRACTION_BITS;
    int part = grain->position & ((1 << FRACTION_BITS) - 1);
    int here = sample_at(speech, index), next = sample_at(speech, index + 1);

    grain->position += grain->step;
    return here + (next - here) * part / (1 << FRACTION_BITS);
}

/* ---- grains ---- */

/* How badly the sound after two places in the recording matches */
static int mismatch(const struct speech *speech, int one, int other)
{
    enum { COMPARED = 32, APART = 7 };
    int difference = 0;

    for (int i = 0; i < COMPARED * APART; i += APART)
        difference += abs(sample_at(speech, one + i) -
                          sample_at(speech, other + i));
    return difference;
}

/* The place at or soon after `from` where the sound goes on most like it
 * does at `like`. A voice repeats itself 80 times a second or more, so there
 * is one within that time; joined there the grains don't rasp. */
static int best_place(const struct speech *speech, int from, int like)
{
    enum { COARSE = 3 };
    int range = speech->recording.rate / 80, best = from, least = INT_MAX;

    for (int place = from; place < from + range; place += COARSE) {
        int found = mismatch(speech, place, like);
        if (found < least) {
            least = found;
            best = place;
        }
    }
    return best;
}

static int32_t grain_step(const struct speech *speech, int speaker)
{
    const struct voice_design *voice = speech->voice;
    int pitch = voice->speakers[speaker].pitch * 100;
    long cosine;

    if (voice->wobble) {
        uint32_t turn = (uint64_t)speech->frames_made * WOBBLE_HERTZ *
                        (1ull << 32) / speech->rate;
        int swing = fp_sincos(turn, &cosine) >> 16;     /* +-32768 */
        pitch += pitch * voice->wobble / 100 * swing / 32768;
    }
    return ((int64_t)speech->recording.rate << FRACTION_BITS) * pitch /
           10000 / speech->rate;
}

static void next_grain(struct speech *speech, int speaker)
{
    struct speaking *state = &speech->speakers[speaker];
    int from = state->time >> FRACTION_BITS;

    state->fading_out = state->fading_in;
    if (!speech->voice->hum_hertz)
        from = best_place(speech, from,
                          state->fading_out.position >> FRACTION_BITS);
    state->fading_in = (struct grain){
        from * (1 << FRACTION_BITS), grain_step(speech, speaker),
    };
    state->age = 0;
    state->time += ((int64_t)speech->recording.rate << FRACTION_BITS) *
                   speech->half_grain / speech->rate *
                   speech->voice->speed / 100;
}

static int speaker_sample(struct speech *speech, int speaker)
{
    struct speaking *state = &speech->speakers[speaker];

    if (state->age == speech->half_grain)
        next_grain(speech, speaker);

    int old = read_grain(speech, &state->fading_out);
    int new = read_grain(speech, &state->fading_in);
    int mixed = old + (new - old) * state->age / speech->half_grain;

    state->age++;
    return mixed * speech->voice->speakers[speaker].loudness / 100;
}

/* ---- */

void speech_start(struct speech *speech, const struct recording *recording,
                  enum voice voice, int rate)
{
    memset(speech, 0, sizeof(*speech));
    speech->recording = *recording;
    speech->voice = &designs[voice];
    speech->rate = rate;
    speech->half_grain = speech->voice->hum_hertz
                       ? rate / speech->voice->hum_hertz
                       : rate * GRAIN_MS / 1000;
    for (int i = 0; i < MAX_SPEAKERS; i++) {
        struct speaking *state = &speech->speakers[i];
        int delay = speech->voice->speakers[i].delay * recording->rate / 1000;

        /* those who are late start before the recording, in silence */
        state->time = -delay * (1 << FRACTION_BITS);
        state->fading_in.position = state->time;
        state->age = speech->half_grain;
    }
}

static bool all_have_ended(const struct speech *speech)
{
    int end = speech->recording.count << FRACTION_BITS;

    for (int i = 0; i < MAX_SPEAKERS; i++)
        if (speech->voice->speakers[i].pitch &&
            speech->speakers[i].time < end)
            return false;
    return true;
}

int speech_read(struct speech *speech, int16_t *samples, int count)
{
    for (int i = 0; i < count; i++) {
        int sum = 0;

        if (speech->speakers[0].age == speech->half_grain &&
            all_have_ended(speech))
            return i;
        for (int j = 0; j < MAX_SPEAKERS; j++)
            if (speech->voice->speakers[j].pitch)
                sum += speaker_sample(speech, j);
        samples[i] = ui_clamp(sum * speech->recording.gain / 256, -32000,
                              32000);
        speech->frames_made++;
    }
    return count;
}
