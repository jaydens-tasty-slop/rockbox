/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Damaged .tempo files: whatever is read from them can be played. Runs for as
 * many seconds as its argument says. */
#include <stdlib.h>
#include <time.h>
#include "../../testing/check.h"
#include "../tempo_file.h"

static const char *const lines[] = {
    "Intro: 8 3/4 90-120 Xxx 0.75 # slowly", "100000 64/64 2000-1/0.001",
    "4 1-2000*1999.99", "2 2/4 120,118,116,114", "0 6/8 120 Xxxxxx",
    "1 1/1 1 . 99999999999", "16 4/4 60-61/16 X.x. 4.0",
};
static struct track track;

static void damage(char *line)
{
    static const char usual[] = "0123456789/-*.,:#Xx \t";
    int length = strlen(line);

    for (int times = rand() % 5; times > 0; times--) {
        char *place = &line[rand() % (length + 1)];
        if (rand() % 3 == 0)
            strcpy(place, lines[rand() % 7]);
        else if (place < line + length)
            *place = rand() % 8 ? usual[rand() % (sizeof(usual) - 1)] : rand();
        length = strlen(line);
    }
}

static void play_beats(struct sequence *sequence)
{
    const struct part *part = &sequence->parts[sequence->at.part];

    sequence->at.bar = rand() % (part->bars ? part->bars : 1000000);
    sequence->at.beat = rand() % part->beats;
    for (int i = 0; i < 20; i++) {
        struct beat beat = sequence_beat(sequence, 48000);
        CHECK(beat.length > 0 && beat.tempo >= 1 && beat.tempo <= 2000);
        CHECK(beat.strength == 'X' || beat.strength == 'x' ||
              beat.strength == '.');
        sequence_advance(sequence);
    }
}

static void read_damaged_track(void)
{
    char line[1000];

    track_clear(&track);
    for (int number = 1; number < rand() % 200; number++) {
        strcpy(line, lines[rand() % 7]);
        damage(line);
        track_add_line(&track, line, number);
    }
    for (int part = 0; part < track.part_count; part++) {
        struct sequence sequence = {
            .parts = track.parts, .part_count = track.part_count,
            .repeat = true, .at.part = part,
        };
        play_beats(&sequence);
    }
}

int main(int argument_count, char **arguments)
{
    time_t end = time(NULL) + (argument_count > 1 ? atoi(arguments[1]) : 1);

    srand(time(NULL));
    while (time(NULL) < end && !facts_wrong)
        read_damaged_track();
    return check_result();
}
