/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "jitter.h"

#define FIRST_TARGET    3
#define LARGEST_TARGET  7       /* 224 ms */
#define BURST           3       /* so many over the target: skip ahead */
#define DRY_MAX         3       /* then it fills up anew */
#define CALM_PACKETS    160     /* 5 s with some to spare: wait for fewer */
#define QUIET_LEVEL     15

/* a before b: negative. The numbers wrap. */
static int distance(uint16_t a, uint16_t b)
{
    return (int16_t)(uint16_t)(a - b);
}

static int slot_of(uint16_t number)
{
    return number % JITTER_SLOTS;
}

static void drop_all(struct jitter *jitter)
{
    for (int i = 0; i < JITTER_SLOTS; i++)
        jitter->full[i] = false;
    jitter->count = 0;
    jitter->playing = false;
    jitter->dry = 0;
}

void jitter_reset(struct jitter *jitter)
{
    drop_all(jitter);
    jitter->ended = jitter->one_too_many = false;
    jitter->target = FIRST_TARGET;
    jitter->spare = JITTER_SLOTS;
    jitter->spare_packets = 0;
    jitter->played = jitter->missing = jitter->skipped = jitter->too_late = 0;
}

static void drop_next(struct jitter *jitter)
{
    int slot = slot_of(jitter->next);

    if (jitter->full[slot])
        jitter->count--;
    jitter->full[slot] = false;
    jitter->next++;
}

static void store(struct jitter *jitter, const uint8_t *bytes, uint16_t number)
{
    int slot = slot_of(number);

    if (!jitter->full[slot])
        jitter->count++;
    jitter->full[slot] = true;
    for (int i = 0; i < SOUND_BYTES; i++)
        jitter->bytes[slot][i] = bytes[i];
    if (distance(number, jitter->newest) > 0)
        jitter->newest = number;
}

void jitter_put(struct jitter *jitter, const uint8_t *bytes, int size,
                long now_ms)
{
    struct sound_packet packet;

    if (!sound_unpack(&packet, bytes, size))
        return;
    if (jitter->count > 0 || jitter->playing)
    {
        int ahead = distance(packet.number, jitter->next);
        if (ahead < 0 && jitter->playing)
        {
            jitter->too_late++;
            return;
        }
        if (ahead < 0 || ahead >= JITTER_SLOTS)
            drop_all(jitter);           /* the link was away */
    }
    if (jitter->count == 0 && !jitter->playing)
    {
        jitter->next = jitter->newest = packet.number;
        jitter->first_came = now_ms;
    }
    jitter->ended = false;
    store(jitter, bytes, packet.number);
}

void jitter_end(struct jitter *jitter)
{
    jitter->ended = true;
}

static bool filled_up(const struct jitter *jitter, long now_ms)
{
    return jitter->count >= jitter->target || jitter->ended
        || now_ms - jitter->first_came >= PACKET_MS(jitter->target);
}

static void skip_burst(struct jitter *jitter)
{
    while (distance(jitter->newest, jitter->next) >= jitter->target + BURST)
    {
        /* down to the target at once: one jump, not several */
        while (distance(jitter->newest, jitter->next) >= jitter->target)
        {
            drop_next(jitter);
            jitter->skipped++;
        }
    }
}

/* Every CALM_PACKETS: if some were left over each time, wait for one fewer */
static void watch_spare(struct jitter *jitter)
{
    if (jitter->count < jitter->spare)
        jitter->spare = jitter->count;
    if (++jitter->spare_packets < CALM_PACKETS)
        return;
    if (jitter->spare > 1)
    {
        jitter->one_too_many = true;
        if (jitter->target > 1)
            jitter->target--;
    }
    jitter->spare = JITTER_SLOTS;
    jitter->spare_packets = 0;
}

static bool next_is_quiet(const struct jitter *jitter)
{
    struct sound_packet packet;
    int slot = slot_of(jitter->next);

    return jitter->full[slot]
        && sound_unpack(&packet, jitter->bytes[slot], SOUND_BYTES)
        && packet.level < QUIET_LEVEL;
}

static enum jitter_result ran_dry(struct jitter *jitter)
{
    if (jitter->ended)
    {
        jitter->playing = jitter->ended = false;
        return JITTER_END;
    }
    /* The late ones are still wanted: they are played later, and with that
     * the delay has grown by the time it was dry. */
    if (jitter->dry++ == 0 && jitter->target < LARGEST_TARGET)
        jitter->target++;
    jitter->spare = 0;
    if (jitter->dry > DRY_MAX)
    {
        jitter->playing = false;
        jitter->dry = 0;
        return JITTER_NOTHING;
    }
    jitter->missing++;
    return JITTER_MISSING;
}

enum jitter_result jitter_take(struct jitter *jitter, const uint8_t **bytes,
                               long now_ms)
{
    int slot;

    if (!jitter->playing)
    {
        if (jitter->count == 0)
        {
            bool was_talk = jitter->ended;
            jitter->ended = false;
            return was_talk ? JITTER_END : JITTER_NOTHING;
        }
        if (!filled_up(jitter, now_ms))
            return JITTER_NOTHING;
        jitter->playing = true;
    }
    if (jitter->count == 0)
        return ran_dry(jitter);
    jitter->dry = 0;
    skip_burst(jitter);
    if (jitter->one_too_many && jitter->count > 1 && next_is_quiet(jitter))
    {
        drop_next(jitter);
        jitter->skipped++;
        jitter->one_too_many = false;
    }
    slot = slot_of(jitter->next);
    if (!jitter->full[slot])
    {
        jitter->next++;
        jitter->missing++;
        return JITTER_MISSING;
    }
    *bytes = jitter->bytes[slot];
    drop_next(jitter);
    jitter->played++;
    watch_spare(jitter);
    return JITTER_PACKET;
}
