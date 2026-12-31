/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "phrase.h"
#include "lib/ui/ui_numbers.h"

/* In blocks of 23 ms */
#define LEAD_IN         9       /* kept from before it was noticed: the start
                                 * of a word is often quiet */
#define BLOCKS_TO_START 3       /* loud ones: not just a click */
#define BLOCKS_TO_STOP  30      /* quiet ones: a pause for breath
                                 * is shorter */
#define TAIL            6       /* of those that are kept */
#define LONGEST_SECONDS 15

/* Speech is so much louder than the room, in quarters of it, and it takes at
 * least so much, of 32767, whatever the room. It ends at two thirds. */
static const struct { unsigned char ratio; short least; }
sensitivities[SENSITIVITIES] = {
    [HEARS_LITTLE] = { 20, 300 }, [HEARS_NORMAL] = { 12, 90 },
    [HEARS_MUCH] = { 8, 24 },
};
#define NOISIEST_ROOM   1500

#define LOUDEST_PEAK    26000   /* what it is played at */
#define MOST_GAIN       (12 * 256)
#define EDGE            256     /* samples that fade in and out */

#define LEAD_IN_SAMPLES (LEAD_IN * PHRASE_BLOCK)

/* The room is learnt this slowly, in blocks */
#define WHILE_QUIET     64
#define WHILE_SPEAKING  400

static struct {
    int16_t *lead_in;           /* apart, so that the last phrase stays */
    int16_t *samples;
    int room, count;
} memory;

static enum sensitivity sensitivity = HEARS_NORMAL;
static struct recording last;
static bool speaking;
static int loud_blocks, quiet_blocks;
static int room_level;          /* how loud it is when nobody speaks, times 16 */
static int level;               /* of the last block */

void phrase_init(int16_t *samples, int room, int rate)
{
    memory.lead_in = samples;
    memory.samples = samples + LEAD_IN_SAMPLES;
    memory.room = MIN(room - LEAD_IN_SAMPLES, LONGEST_SECONDS * rate) /
                  PHRASE_BLOCK * PHRASE_BLOCK;
    last = (struct recording){ .samples = memory.samples, .rate = rate };
    room_level = sensitivities[sensitivity].least * 16 / 2;
    phrase_wait();
}

void phrase_wait(void)
{
    speaking = false;
    loud_blocks = quiet_blocks = 0;
    level = 0;
    memset(memory.lead_in, 0, LEAD_IN_SAMPLES * sizeof(int16_t));
}

/* ---- how loud ---- */

static int block_level(const int16_t *block)
{
    int sum = 0;

    for (int i = 0; i < PHRASE_BLOCK; i++)
        sum += abs(block[i]);
    return sum / PHRASE_BLOCK;
}

/* Follows the quiet at once and the loud slowly: a fan that starts is the
 * room after some seconds */
static void learn_room(int slowness)
{
    int difference = level * 16 - room_level;

    room_level += difference < 0 ? difference / 4 : difference / slowness;
    room_level = ui_clamp(room_level, 16, NOISIEST_ROOM * 16);
}

static int start_level(void)
{
    return MAX(room_level * sensitivities[sensitivity].ratio / (16 * 4),
               sensitivities[sensitivity].least);
}

void phrase_set_sensitivity(enum sensitivity new_sensitivity)
{
    sensitivity = new_sensitivity;
}

void phrase_levels(int *room, int *least)
{
    *room = room_level / 16;
    *least = start_level();
}

int phrase_loudness(void)
{
    return MIN(level * 25 / start_level(), 100);
}

/* ---- keeping it ---- */

static void append(const int16_t *block)
{
    memcpy(memory.samples + memory.count, block,
           PHRASE_BLOCK * sizeof(*block));
    memory.count += PHRASE_BLOCK;
}

static void append_lead_in(const int16_t *block)
{
    int kept = LEAD_IN_SAMPLES - PHRASE_BLOCK;

    memmove(memory.lead_in, memory.lead_in + PHRASE_BLOCK,
            kept * sizeof(*block));
    memcpy(memory.lead_in + kept, block, PHRASE_BLOCK * sizeof(*block));
}

static void begin(void)
{
    speaking = true;
    quiet_blocks = 0;
    last.count = 0;
    memcpy(memory.samples, memory.lead_in,
           LEAD_IN_SAMPLES * sizeof(int16_t));
    memory.count = LEAD_IN_SAMPLES;
}

static void fade_edges(void)
{
    int16_t *start = memory.samples, *end = start + memory.count - 1;

    for (int i = 0; i < EDGE; i++) {
        start[i] = start[i] * i / EDGE;
        end[-i] = end[-i] * i / EDGE;
    }
}

static void complete(void)
{
    int peak = 1;

    if (quiet_blocks > TAIL)
        memory.count -= (quiet_blocks - TAIL) * PHRASE_BLOCK;
    fade_edges();
    for (int i = 0; i < memory.count; i++)
        peak = MAX(peak, abs(memory.samples[i]));
    last.count = memory.count;
    last.peak = peak;
    last.gain = MIN(LOUDEST_PEAK * 256 / peak, MOST_GAIN);
}

/* ---- */

static enum hearing hear_nothing(const int16_t *block)
{
    append_lead_in(block);
    loud_blocks = level > start_level() ? loud_blocks + 1 : 0;
    if (loud_blocks == 0)
        learn_room(WHILE_QUIET);
    if (loud_blocks < BLOCKS_TO_START)
        return HEARING_NOTHING;
    begin();
    return HEARING_SPEECH;
}

static enum hearing hear_speech(const int16_t *block)
{
    append(block);
    quiet_blocks = level < start_level() * 2 / 3 ? quiet_blocks + 1 : 0;
    learn_room(WHILE_SPEAKING);
    if (quiet_blocks < BLOCKS_TO_STOP &&
        memory.count + PHRASE_BLOCK <= memory.room)
        return HEARING_SPEECH;
    complete();
    speaking = false;
    return HEARING_COMPLETE;
}

enum hearing phrase_hear(const int16_t block[PHRASE_BLOCK])
{
    level = block_level(block);
    return speaking ? hear_speech(block) : hear_nothing(block);
}

const struct recording *phrase_last(void)
{
    return last.count ? &last : NULL;
}
