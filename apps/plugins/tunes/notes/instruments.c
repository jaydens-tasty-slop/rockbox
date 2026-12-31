/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The instruments, worked out rather than recorded. Each is a sum of sines:
 * a beginning in which the higher ones fade, as in most real instruments,
 * and then a loop. Every sine goes through whole turns in the loop, so it has
 * no seam. Pairs of sines a little apart make an ensemble. */
#include "midi.h"

#define RANGES          5               /* waves for one instrument */
#define FIRST_ROOT      36              /* key of the lowest wave */
#define RANGE_KEYS      16              /* keys to the next */
#define MOST_PARTIALS   16
#define LONG_LOOP       8192            /* for ensembles */
#define LOUDNESS        8500            /* root of the mean square */
#define ENVELOPE_POINTS 6

enum family {
    PIANO, ELECTRIC_PIANO, HARPSICHORD, BELLS, MALLETS, ORGAN, ACCORDION,
    GUITAR, OVERDRIVE, BASS, SYNTH_BASS, STRINGS, PLUCKED_STRINGS, CHOIR,
    BRASS, REEDS, FLUTE, SQUARE_LEAD, SAW_LEAD, PAD, FAMILIES
};

/* What a wave may take, from the most memory to the least. The last ones are
 * plain: ensembles have a single player, and little or nothing is left of how
 * a note begins, but every note is played. */
struct saving {
    enum { EACH_RANGE, TWO_RANGES, ONE_RANGE } ranges;
    bool ensembles;
    short beginning;                    /* ms at most */
    short loop;                         /* frames, about */
};

static const struct saving savings[MOST_THRIFT + 1] = {
    { EACH_RANGE, true, INT16_MAX, 2048 },
    { TWO_RANGES, true, INT16_MAX, 2048 },
    { ONE_RANGE, true, INT16_MAX, 2048 },
    { EACH_RANGE, false, 60, 512 },
    { EACH_RANGE, false, 0, 256 },
    { TWO_RANGES, false, 0, 128 },
    { ONE_RANGE, false, 0, 128 },
};

struct recipe {
    ui_text_id name;
    /* Of each sine: its loudness, and its frequency in hundredths of the
     * note's if they aren't 1, 2, 3... */
    uint8_t partials[MOST_PARTIALS];
    const uint16_t *ratios;
    uint8_t spread;                     /* of an ensemble, turns in a loop */
    uint8_t knock;                      /* noise as it begins, percent */
    short beginning;                    /* ms before the loop */
    short half_time;                    /* ms for the first sine to halve; */
    uint8_t brightness_fades;           /* the nth: 1 + n x this / 16 faster */
    /* The envelope: ms to full, ms to `held` percent, then ms to nothing (0:
     * it stays), and ms once the key is up */
    short attack, decay;
    uint8_t held;
    short fade, release;
    uint8_t loudness;                   /* percent */
};

static const uint16_t vibraphone_ratios[] = { 100, 400, 1000 };
static const uint16_t bell_ratios[] = { 100, 200, 276, 540, 893 };
static const uint16_t organ_ratios[] = { 50, 100, 150, 200, 300, 400, 600,
                                         800 };
static const uint16_t tine_ratios[] = { 100, 200, 300, 1400 };

static const struct recipe recipes[FAMILIES] = {
    [PIANO] = { TUNES_SOUND_PIANO,
        { 100, 62, 38, 30, 20, 14, 7, 9, 6, 4, 3, 2 }, NULL, 0, 14, 420, 900,
        6, 2, 900, 45, 6000, 180, 110 },
    [ELECTRIC_PIANO] = { TUNES_SOUND_ELECTRIC_PIANO,
        { 100, 22, 8, 16 }, tine_ratios, 1, 0, 380, 700, 12, 3, 1200, 50, 5000,
        160, 105 },
    [HARPSICHORD] = { TUNES_SOUND_HARPSICHORD,
        { 70, 80, 75, 60, 55, 50, 40, 35, 28, 22, 18, 14, 10, 8 }, NULL, 0, 20,
        300, 700, 3, 1, 700, 40, 2500, 90, 70 },
    [BELLS] = { TUNES_SOUND_BELLS,
        { 100, 20, 45, 25, 12 }, bell_ratios, 0, 0, 500, 900, 10, 1, 1200, 40,
        4000, 900, 75 },
    [MALLETS] = { TUNES_SOUND_MALLETS,
        { 100, 30, 10 }, vibraphone_ratios, 0, 10, 250, 300, 30, 1, 350, 30,
        1500, 300, 100 },
    [ORGAN] = { TUNES_SOUND_ORGAN,
        { 55, 100, 30, 75, 55, 45, 25, 20 }, organ_ratios, 1, 0, 40, 0, 0, 8,
        100, 100, 0, 70, 70 },
    [ACCORDION] = { TUNES_SOUND_ACCORDION,
        { 100, 70, 85, 50, 60, 35, 30, 20, 16, 10 }, NULL, 2, 0, 40, 0, 0, 40,
        100, 95, 0, 90, 65 },
    [GUITAR] = { TUNES_SOUND_GUITAR,
        { 100, 70, 50, 25, 5, 18, 20, 16, 8, 2, 6, 6 }, NULL, 0, 16, 400, 500,
        8, 1, 700, 40, 3500, 150, 105 },
    [OVERDRIVE] = { TUNES_SOUND_ELECTRIC_GUITAR,
        { 80, 90, 85, 70, 65, 55, 45, 42, 34, 30, 24, 20, 16, 12 }, NULL, 2,
        10, 200, 0, 0, 4, 1500, 80, 9000, 110, 60 },
    [BASS] = { TUNES_SOUND_BASS,
        { 100, 75, 40, 24, 14, 9, 5, 3 }, NULL, 0, 12, 350, 700, 8, 2, 700, 55,
        4500, 90, 135 },
    [SYNTH_BASS] = { TUNES_SOUND_BASS,
        { 100, 60, 50, 36, 30, 22, 18, 13, 10, 7 }, NULL, 1, 0, 220, 260, 10,
        2, 400, 60, 6000, 80, 110 },
    [STRINGS] = { TUNES_SOUND_STRINGS,
        { 100, 62, 48, 34, 30, 20, 15, 12, 9, 7, 5, 4 }, NULL, 5, 0, 60, 0, 0,
        90, 300, 90, 0, 260, 85 },
    [PLUCKED_STRINGS] = { TUNES_SOUND_PLUCKED,
        { 100, 55, 35, 20, 12, 8, 5, 3 }, NULL, 0, 18, 250, 220, 12, 1, 300,
        30, 1500, 160, 120 },
    [CHOIR] = { TUNES_SOUND_CHOIR,
        { 100, 85, 50, 22, 10, 12, 8, 4 }, NULL, 6, 0, 60, 0, 0, 120, 300, 92,
        0, 300, 90 },
    [BRASS] = { TUNES_SOUND_BRASS,
        { 75, 100, 92, 78, 60, 46, 34, 24, 17, 12, 8, 5 }, NULL, 1, 6, 90, 0,
        0, 35, 200, 85, 0, 110, 75 },
    [REEDS] = { TUNES_SOUND_REEDS,
        { 100, 28, 70, 22, 42, 18, 24, 10, 12, 6, 6 }, NULL, 1, 4, 60, 0, 0,
        35, 200, 90, 0, 90, 75 },
    [FLUTE] = { TUNES_SOUND_FLUTE,
        { 100, 34, 12, 5, 2 }, NULL, 1, 12, 90, 0, 0, 50, 200, 92, 0, 110, 95
        },
    [SQUARE_LEAD] = { TUNES_SOUND_LEAD,
        { 100, 0, 33, 0, 20, 0, 14, 0, 11, 0, 9, 0, 7 }, NULL, 1, 0, 40, 0, 0,
        5, 200, 90, 0, 80, 60 },
    [SAW_LEAD] = { TUNES_SOUND_LEAD,
        { 100, 50, 33, 25, 20, 17, 14, 12, 11, 10, 9, 8, 7, 6 }, NULL, 2, 0,
        40, 0, 0, 5, 200, 90, 0, 90, 65 },
    [PAD] = { TUNES_SOUND_PAD,
        { 100, 50, 38, 20, 16, 8, 6, 3 }, NULL, 7, 0, 60, 0, 0, 250, 500, 95,
        0, 600, 80 },
};

/* General MIDI's 128 programs in groups of eight, or one by one */
static const uint8_t families[MIDI_PROGRAMS] = {
    PIANO, PIANO, PIANO, PIANO, ELECTRIC_PIANO, ELECTRIC_PIANO, HARPSICHORD,
    HARPSICHORD,
    BELLS, BELLS, BELLS, MALLETS, MALLETS, MALLETS, BELLS, PLUCKED_STRINGS,
    ORGAN, ORGAN, ORGAN, ORGAN, ACCORDION, ACCORDION, ACCORDION, ACCORDION,
    GUITAR, GUITAR, GUITAR, GUITAR, GUITAR, OVERDRIVE, OVERDRIVE, OVERDRIVE,
    BASS, BASS, BASS, BASS, BASS, BASS, SYNTH_BASS, SYNTH_BASS,
    STRINGS, STRINGS, STRINGS, STRINGS, STRINGS, PLUCKED_STRINGS,
    PLUCKED_STRINGS, MALLETS,
    STRINGS, STRINGS, STRINGS, STRINGS, CHOIR, CHOIR, CHOIR, BRASS,
    BRASS, BRASS, BRASS, BRASS, BRASS, BRASS, BRASS, BRASS,
    REEDS, REEDS, REEDS, REEDS, REEDS, REEDS, REEDS, REEDS,
    FLUTE, FLUTE, FLUTE, FLUTE, FLUTE, FLUTE, FLUTE, FLUTE,
    SQUARE_LEAD, SAW_LEAD, FLUTE, SAW_LEAD, SAW_LEAD, CHOIR, SAW_LEAD,
    SAW_LEAD,
    PAD, PAD, SAW_LEAD, CHOIR, PAD, PAD, CHOIR, PAD,
    PAD, PAD, BELLS, PAD, BELLS, PAD, PAD, PAD,
    GUITAR, GUITAR, GUITAR, PLUCKED_STRINGS, MALLETS, REEDS, STRINGS, REEDS,
    BELLS, BELLS, MALLETS, MALLETS, MALLETS, MALLETS, MALLETS, PAD,
    PAD, FLUTE, PAD, FLUTE, BELLS, PAD, PAD, MALLETS,
};

static const struct recipe *recipe_of(int program)
{
    return &recipes[families[program]];
}

const char *instrument_name(int program)
{
    return ui_tr(recipe_of(program)->name);
}

const char *program_name(int program)
{
    return ui_tr(TUNES_FIRST_OWN + program);
}

int instrument_loudness(int program)
{
    return recipe_of(program)->loudness;
}

/* ---- the envelope ---- */

/* The synthesizer adds a step to 0..255 << 20 for every frame. A step is
 * (byte & 63) << 10, times 8 for each of the four values of the byte's top
 * bits below 3. */
static uint8_t envelope_rate(int milliseconds)
{
    int step = (255 << 10) / (MAX(milliseconds, 1) * 441 / 10);
    int range = 3;

    while (step > 63 && range > 0) {
        step >>= 3;
        range--;
    }
    return range << 6 | ui_clamp(step, 1, 63);
}

static void set_envelope(struct GWaveform *wave, const struct recipe *recipe,
                         uint8_t *points)
{
    int held = 250 * recipe->held / 100;
    uint8_t *rates = points, *levels = points + ENVELOPE_POINTS;

    rates[0] = envelope_rate(recipe->attack);
    levels[0] = 250;
    rates[1] = envelope_rate(recipe->decay);
    levels[1] = held;
    /* it stays at the third until the key is up */
    rates[2] = envelope_rate(recipe->fade ? recipe->fade : INT16_MAX);
    levels[2] = recipe->fade ? 0 : held;
    for (int i = 3; i < ENVELOPE_POINTS; i++) {
        rates[i] = envelope_rate(recipe->release);
        levels[i] = 0;
    }
    wave->envRate = rates;
    wave->envOffset = levels;
}

/* ---- waves ---- */

/* One sine as the wave is made */
struct partial {
    uint32_t phase, step;
    int loudness, fade;
};

static struct partial sines[2 * MOST_PARTIALS];
static int sine_count;

/* `turns` in the loop, which is `loop` frames */
static void add_sine(int turns, int loop, int loudness, int half_time)
{
    struct partial *sine = &sines[sine_count++];

    sine->step = ((uint64_t)turns << 32) / loop;
    sine->phase = sine_count * 0x35000000u;     /* not all at once */
    sine->loudness = loudness;
    sine->fade = wave_fade(half_time);
}

/* `turns` of the note itself in the loop. `highest` is where sines must stop
 * so that the highest key of the range can't hear them come back down. */
static void choose_sines(const struct recipe *recipe, int turns, int loop,
                         int highest, bool is_ensemble)
{
    sine_count = 0;
    for (int i = 0; i < MOST_PARTIALS; i++) {
        int ratio = recipe->ratios && recipe->partials[i] ? recipe->ratios[i]
                                                          : 100 * (i + 1);
        int own_turns = (turns * ratio + 50) / 100;
        int loudness = recipe->partials[i] << 8;
        int half = recipe->half_time * 16 /
                   (16 + i * recipe->brightness_fades);

        if (!loudness || own_turns >= highest)
            continue;
        if (!is_ensemble) {
            add_sine(own_turns, loop, loudness, half);
            continue;
        }
        int apart = MAX(recipe->spread * ratio / 200, 1);
        add_sine(own_turns, loop, loudness * 5 / 8, half);
        add_sine(own_turns + apart, loop, loudness * 5 / 8, half);
    }
}

/* So that every instrument is about as loud */
static void even_out(void)
{
    int64_t square = 1;
    int root = 1;

    for (int i = 0; i < sine_count; i++)
        square += (int64_t)sines[i].loudness * sines[i].loudness / 2;
    while ((int64_t)root * root < square)
        root += root / 16 + 1;
    for (int i = 0; i < sine_count; i++)
        sines[i].loudness = (int64_t)sines[i].loudness * LOUDNESS / root;
}

static void add_block(int32_t *block, struct partial *sine, int count,
                      bool fades)
{
    for (int i = 0; i < count; i++) {
        block[i] += wave_sine(sine->phase) * sine->loudness >> 15;
        sine->phase += sine->step;
    }
    if (fades)
        sine->loudness = (int64_t)sine->loudness * sine->fade >> 16;
}

/* Low noise that is gone in a few blocks: a hammer, a finger, a breath */
static int low;

static void add_knock(int32_t *block, int count, int loudness)
{
    for (int i = 0; i < count; i++) {
        low += (wave_noise() - low) / 6;
        block[i] += low * loudness / 100;
    }
}

static void make_wave(struct GWaveform *wave, const struct recipe *recipe,
                      int beginning, int size)
{
    static int32_t block[WAVE_BLOCK];
    int knock = recipe->knock;

    for (int at = 0; at < size; at += WAVE_BLOCK) {
        int count = MIN(size - at, WAVE_BLOCK);

        memset(block, 0, sizeof(block));
        for (int i = 0; i < sine_count; i++)
            add_block(block, &sines[i], count, at + WAVE_BLOCK <= beginning);
        if (knock && at < beginning)
            add_knock(block, count, knock);
        knock = knock * 3 / 4;
        wave_store(wave, at, block, count);
    }
}

/* The loop is what is left when the sines have faded for the whole beginning.
 * Without that it is as in the middle of it. */
static void fade_sines(int frames)
{
    for (int at = 0; at < frames; at += WAVE_BLOCK)
        for (int i = 0; i < sine_count; i++)
            sines[i].loudness = (int64_t)sines[i].loudness * sines[i].fade
                                >> 16;
}

static int beginning_frames(int milliseconds)
{
    return milliseconds * WAVE_RATE / 1000 & -WAVE_BLOCK;
}

static struct GWaveform *make_range(const struct recipe *recipe, int range,
                                    const struct saving *saving)
{
    int root = FIRST_ROOT + range * RANGE_KEYS;
    int period = (WAVE_RATE * 1000 + freqtable[root] / 2) / freqtable[root];
    bool is_ensemble = recipe->spread && saving->ensembles;
    int turns = (is_ensemble ? LONG_LOOP : saving->loop) / period & ~1;
    int loop = MAX(turns, 2) * period;
    int whole = beginning_frames(recipe->beginning);
    int beginning = MIN(beginning_frames(saving->beginning), whole);
    /* the last range goes up by more than an octave */
    int highest = range == RANGES - 1 ? loop / 5 : loop * 9 / 20;
    struct GWaveform *wave = wave_new(beginning + loop,
                                      WAVE_RATE * 1000 / period);
    uint8_t *envelope = memory_take(2 * ENVELOPE_POINTS);

    if (!wave || !envelope)
        return NULL;
    if (sounds_are_only_measured)
        return wave;
    choose_sines(recipe, loop / period, loop, highest, is_ensemble);
    even_out();
    fade_sines((whole - beginning) / 2);
    make_wave(wave, recipe, beginning, beginning + loop);
    memcpy(wave->data + beginning + loop, wave->data + beginning,
           WAVE_PAD * sizeof(int16_t));
    wave->startLoop = beginning;
    wave->endLoop = beginning + loop;
    wave->mode = LOOP_ENABLED;
    set_envelope(wave, recipe, envelope);
    return wave;
}

/* ---- which are needed ---- */

static int range_of(int key)
{
    return ui_clamp((key - FIRST_ROOT + RANGE_KEYS / 2) / RANGE_KEYS, 0,
                    RANGES - 1);
}

/* A bit for each group of keys that the song plays with a family's programs
 * that have no sound from the card */
static uint32_t keys_played(int family)
{
    uint32_t keys = 0;

    for (int program = 0; program < MIDI_PROGRAMS; program++)
        if (families[program] == family && !patchSet[program])
            keys |= midi_song.program_keys[program];
    return keys;
}

/* A group is never in two ranges */
static int ranges_with(uint32_t keys)
{
    int ranges = 0;

    for (int key = 0; key < MIDI_KEYS; key += KEYS_IN_GROUP)
        if (keys >> (key / KEYS_IN_GROUP) & 1)
            ranges |= 1 << range_of(key);
    return ranges;
}

/* The other group of the same eight keys too */
static uint32_t in_pairs(uint32_t keys)
{
    return keys | (keys & 0x55555555) << 1 | (keys >> 1 & 0x55555555);
}

/* With less memory fewer waves have to do: two, then one in the middle */
static int fewer_ranges(int needed, int wanted)
{
    static const uint8_t two[RANGES] = { 1, 1, 3, 3, 3 };
    int fewer = 0;

    if (!needed || wanted == EACH_RANGE)
        return needed;
    if (wanted == ONE_RANGE)
        return 1 << (RANGES / 2);
    for (int i = 0; i < RANGES; i++)
        if (needed & 1 << i)
            fewer |= 1 << two[i];
    return fewer;
}

/* The nearest range there is */
static int nearest_range(int ranges, int wanted)
{
    for (int apart = 0; apart < RANGES; apart++) {
        if (wanted >= apart && ranges & 1 << (wanted - apart))
            return wanted - apart;
        if (ranges & 1 << (wanted + apart))
            return wanted + apart;
    }
    return 0;
}

/* Of the ranges there could be, those that the played ones are heard with */
static int ranges_heard(int ranges, int played)
{
    int heard = 0;

    for (int i = 0; i < RANGES; i++)
        if (played & 1 << i)
            heard |= 1 << nearest_range(ranges, i);
    return heard;
}

/* The noise goes on as if the wave had been made. Waves for keys next to those
 * that are played once were, and what follows is to sound as it did. */
static void pass_over_knock(const struct recipe *recipe)
{
    int32_t block[WAVE_BLOCK] = { 0 };      /* nobody hears it */

    for (int knock = recipe->knock; knock; knock = knock * 3 / 4)
        add_knock(block, WAVE_BLOCK, knock);
}

static struct GPatch *make_family(int family, int ranges, int passed_over,
                                  const struct saving *saving)
{
    struct GPatch *patch = patch_new(RANGES);

    if (!patch)
        return NULL;
    for (int i = 0; i < RANGES; i++) {
        if (passed_over & 1 << i)
            pass_over_knock(&recipes[family]);
        if (!(ranges & 1 << i))
            continue;
        patch->waveforms[i] = make_range(&recipes[family], i, saving);
        if (!patch->waveforms[i])
            return NULL;
    }
    for (int key = 0; key < MIDI_KEYS; key++)
        patch->noteTable[key] = nearest_range(ranges, range_of(key));
    return patch;
}

/* Programs the song doesn't use get a sound too: the synthesizer looks at
 * them all */
static void fill_the_rest(void)
{
    struct GPatch *any = NULL;

    for (int i = 0; i < MIDI_PROGRAMS && !any; i++)
        any = patchSet[i];
    for (int i = 0; i < MIDI_PROGRAMS; i++)
        if (!patchSet[i])
            patchSet[i] = any;
}

bool instruments_make(int thrift)
{
    const struct saving *saving = &savings[thrift];
    struct GPatch *made[FAMILIES];

    waves_start();
    low = 0;
    for (int family = 0; family < FAMILIES; family++) {
        uint32_t keys = keys_played(family);
        int nearby = fewer_ranges(ranges_with(in_pairs(keys)),
                                  saving->ranges);
        int ranges = ranges_heard(nearby, ranges_with(keys));

        /* a song of drums alone needs one all the same */
        if (family == PIANO && !ranges)
            ranges = 1 << range_of(60);
        made[family] = ranges ? make_family(family, ranges, nearby & ~ranges,
                                            saving) : NULL;
        if (ranges && !made[family])
            return false;
    }
    for (int i = 0; i < MIDI_PROGRAMS; i++)
        if (!patchSet[i])
            patchSet[i] = made[families[i]];
    fill_the_rest();
    return true;
}
