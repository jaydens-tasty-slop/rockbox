/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The jitter buffer behind links of different quality: how much later sound
 * is heard than on a perfect link, and how much is missing */
#include "talkie_check.h"
#include "jitter.h"

#define PACKET_LENGTH   (SOUND_SAMPLES * 1000.0 / SOUND_RATE)
#define TICK_MS         20      /* how often the plugin looks */
#define SPEAKER_LOW_MS  60      /* it hands over a packet below this */

enum { MINUTES = 5, PACKETS = MINUTES * 60 * 1000 / 32 };

struct link
{
    const char *name;
    int delay_min, delay_max;
    int lost_percent;
    int stall_every, stall;     /* ms: nothing arrives, then all at once */
    int delay_allowed, missing_allowed;     /* ms mean, percent */
};

static const struct link links[] = {
    { "steady 30 ms",               30,  30, 0,    0,   0, 150,  1 },
    { "10-60 ms",                   10,  60, 0,    0,   0, 190,  1 },
    { "10-200 ms",                  10, 200, 0,    0,   0, 420,  2 },
    { "10-60 ms, 5% lost",          10,  60, 5,    0,   0, 190,  7 },
    { "10-200 ms, 5% lost",         10, 200, 5,    0,   0, 420,  8 },
    { "stalls 400 ms every 5 s",    10,  60, 0, 5000, 400, 420, 15 },
};

static struct jitter jitter;
static double arrival[PACKETS];         /* ms; negative: lost */
static double heard_after[PACKETS];

/* In order, as player_link.h promises: one that is late holds up the rest */
static void make_arrivals(const struct link *link)
{
    double last = 0;

    for (int i = 0; i < PACKETS; i++)
    {
        double sent = (i + 1) * PACKET_LENGTH;
        double due = sent + link->delay_min
                   + rand() % (link->delay_max - link->delay_min + 1);
        double into_stall = link->stall ? fmod(due, link->stall_every)
                                        : link->stall;
        if (into_stall < link->stall)
            due += link->stall - into_stall;
        last = fmax(last, due);
        arrival[i] = rand() % 100 < link->lost_percent ? -1 : last;
    }
}

static int compare(const void *a, const void *b)
{
    double difference = *(const double *)a - *(const double *)b;
    return (difference > 0) - (difference < 0);
}

static void put(int index, long now)
{
    static uint8_t bytes[SOUND_BYTES];

    bytes[0] = MESSAGE_SOUND;
    bytes[3] = index % 50 < 40 ? 60 : 5;        /* pauses between words */
    sound_set_number(bytes, 60000 + index);
    jitter_put(&jitter, bytes, sizeof(bytes), now);
}

static void run(const struct link *link)
{
    double speaker_until = 0, mean = 0, missing;
    int arrived = 0, heard = 0, silent = 0, last_index = -1;
    const uint8_t *bytes;

    make_arrivals(link);
    jitter_reset(&jitter);
    for (long now = 0; now < PACKETS * PACKET_LENGTH; now += TICK_MS)
    {
        while (arrived < PACKETS && arrival[arrived] <= now)
        {
            if (arrival[arrived] >= 0)
                put(arrived, now);
            arrived++;
        }
        if (speaker_until < now)
        {
            silent += heard > 0 ? now - speaker_until : 0;
            speaker_until = now;
        }
        while (speaker_until - now < SPEAKER_LOW_MS)
        {
            enum jitter_result result = jitter_take(&jitter, &bytes, now);
            if (result == JITTER_NOTHING)
                break;
            if (result == JITTER_PACKET)
            {
                struct sound_packet packet;
                CHECK(sound_unpack(&packet, bytes, SOUND_BYTES));
                int index = (uint16_t)(packet.number - 60000);
                CHECK(index > last_index);              /* never backwards */
                last_index = index;
                heard_after[heard] = speaker_until - (index + 1) * PACKET_LENGTH;
                mean += heard_after[heard++];
            }
            speaker_until += PACKET_LENGTH;
        }
    }
    CHECK(heard > PACKETS / 2);
    mean /= heard;
    qsort(heard_after, heard, sizeof(heard_after[0]), compare);
    missing = 100.0 * (PACKETS - heard) / PACKETS;
    printf("  %-25s heard after %3.0f ms (95%%: %3.0f), %4.1f%% missing: "
           "%d filled in, %d skipped, %d ms silent of %d s\n", link->name,
           mean, heard_after[heard * 95 / 100], missing, jitter.missing,
           jitter.skipped, silent, MINUTES * 60);
    CHECK(mean < link->delay_allowed);
    CHECK(missing <= link->missing_allowed);
}

static int take_until(enum jitter_result wanted, int most, long now)
{
    const uint8_t *bytes;
    int taken = 0;

    while (jitter_take(&jitter, &bytes, now) != wanted)
        CHECK(++taken < most);
    return taken;
}

/* A short word, shorter than the target, is heard; its end is told once */
static void test_short_talk(void)
{
    const uint8_t *bytes;

    jitter_reset(&jitter);
    CHECK(jitter_take(&jitter, &bytes, 0) == JITTER_NOTHING);
    put(0, 0);
    CHECK(jitter_take(&jitter, &bytes, 0) == JITTER_NOTHING);
    jitter_end(&jitter);
    CHECK(jitter_take(&jitter, &bytes, 0) == JITTER_PACKET);
    CHECK(jitter_take(&jitter, &bytes, 0) == JITTER_END);
    CHECK(jitter_take(&jitter, &bytes, 0) == JITTER_NOTHING);
    /* and one without an end message, after a moment */
    put(1, 100);
    CHECK(jitter_take(&jitter, &bytes, 300) == JITTER_PACKET);
}

/* After a lost link the numbers have gone on; a burst is not played in full */
static void test_jumps(void)
{
    jitter_reset(&jitter);
    for (int i = 0; i < 4; i++)
        put(i, 0);
    take_until(JITTER_NOTHING, 10, 500);
    for (int i = 500; i < 514; i++)
        put(i, 1000);
    take_until(JITTER_NOTHING, 12, 1000);
    CHECK(jitter.skipped >= 5);
    /* twice, too late, and far off */
    put(600, 2000);
    put(600, 2000);
    CHECK(jitter.count == 1);
    put(630, 2000);
    CHECK(jitter.count == 1);
    jitter_end(&jitter);
    CHECK(take_until(JITTER_END, 5, 2000) == 1);
}

int main(void)
{
    srand(1);
    test_short_talk();
    test_jumps();
    for (int i = 0; i < (int)(sizeof(links) / sizeof(links[0])); i++)
        run(&links[i]);
    printf("ok     talkie: jitter buffer\n");
    return 0;
}
