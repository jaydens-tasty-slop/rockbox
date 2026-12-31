/* SPDX-License-Identifier: GPL-2.0-or-later */
/* .tempo files: what a line means, heard at 44100 frames a second */
#include "../../testing/check.h"
#include "../tempo_file.h"
#include "output.h"

static struct track track;

static void read_lines(const char *text)
{
    char line[1024];
    int number = 1;

    track_clear(&track);
    while (*text) {
        size_t length = strcspn(text, "\n");
        memcpy(line, text, length);
        line[length] = '\0';
        track_add_line(&track, line, number++);
        text += length + (text[length] == '\n');
    }
}

static void play_track(const char *text)
{
    read_lines(text);
    CHECK_NUMBER(track.error_count, 0);
    output_reset(44100);
    engine_sequence = (struct sequence){
        .parts = track.parts, .part_count = track.part_count,
    };
    engine_play();
    output_play(60);
}

static long gap_after(int click)
{
    return clicks[click + 1].frame - clicks[click].frame;
}

/* ---- parts ---- */

static void test_bars_and_tempo(void)
{
    play_track("8 120");
    CHECK_NUMBER(click_count, 32);
    CHECK_NUMBER(gap_after(0), 22050);
    CHECK_NUMBER(clicks[4].kind, CLICK_ACCENT);
    CHECK_NUMBER(clicks[5].kind, CLICK_NORMAL);
    /* the last beat has its length too, then it is over */
    CHECK_NEAR(output_frame(), clicks[31].frame + 22050, 256);
    CHECK(!engine_poll());
    CHECK(!engine_running());
}

/* The tempo counts quarters, whatever the meter is */
static void test_meter(void)
{
    play_track("2 6/8 120\n1 2/2 120");
    CHECK_NUMBER(click_count, 14);
    CHECK_NUMBER(gap_after(0), 11025);
    CHECK_NUMBER(clicks[6].kind, CLICK_ACCENT);
    CHECK_NUMBER(clicks[7].kind, CLICK_NORMAL);
    CHECK_NUMBER(gap_after(12), 44100);
}

static void test_pattern_and_volume(void)
{
    play_track("1 4/4 60 X.xX 0.5\n1 3/4 60 2\n1 60 .xxx");
    CHECK_NUMBER(click_count, 3 + 3 + 3);
    CHECK_NUMBER(gap_after(0), 2 * 44100);
    CHECK_NUMBER(clicks[2].kind, CLICK_ACCENT);
    CHECK_NUMBER(clicks[0].gain, 128);
    CHECK_NUMBER(clicks[3].gain, 512);
    CHECK_NUMBER(clicks[6].gain, 256);
}

/* ---- tempos that change ---- */

/* 60 to 120 in 16 quarters is 3.75 more each quarter. They take
 * ln(120/60) / 3.75 minutes. */
static void test_faster_over_the_part(void)
{
    play_track("4 60-120\n1 120");
    CHECK_NEAR(clicks[16].frame - clicks[0].frame, 489086, 1);
    CHECK_NUMBER(gap_after(16), 22050);
}

static void test_slower_over_the_part(void)
{
    play_track("4 120-60\n1 60");
    CHECK_NEAR(clicks[16].frame - clicks[0].frame, 489086, 1);
}

static void test_faster_each_bar(void)
{
    play_track("4 60-80*10");
    CHECK_NEAR(clicks[8].frame - clicks[0].frame,
               log(80 / 60.0) / 2.5 * 60 * 44100, 1);
    CHECK_NUMBER(gap_after(8), 33075);          /* it stays at 80 */
    CHECK_NUMBER(gap_after(14), 33075);
}

static void test_faster_every_some_bars(void)
{
    play_track("8 60-62/2\n1 62");
    CHECK_NEAR(clicks[16].frame - clicks[0].frame,
               log(62 / 60.0) / 0.125 * 60 * 44100, 1);
}

static void test_tempo_of_each_beat(void)
{
    static const int gaps[] = { 22050, 44100, 11025, 22050, 44100 };

    play_track("2 3/4 120,60,240,120,60,30");
    CHECK_NUMBER(click_count, 6);
    for (int i = 0; i < 5; i++)
        CHECK_NUMBER(gap_after(i), gaps[i]);
}

/* ---- lines ---- */

static void test_labels_and_comments(void)
{
    read_lines("# A song: with a comment\n\n"
               "Intro: 4 120\n"
               "  verse one:  8 3/4 90 Xxx 0.8  # slowly: now\n");
    CHECK_NUMBER(track.error_count, 0);
    CHECK_NUMBER(track.part_count, 2);
    CHECK_TEXT(track.parts[0].label, "Intro");
    CHECK_TEXT(track.parts[1].label, "verse one");
    CHECK_NUMBER(track.parts[1].bars, 8);
    CHECK_NUMBER(track.parts[1].beats, 3);
    CHECK_TEXT(track.parts[1].pattern, "Xxx");
}

static void check_error(const char *line, enum tempo_error error)
{
    char text[200];

    snprintf(text, sizeof(text), "4 120\n%s\n4 100\n", line);
    read_lines(text);
    check_number(track.first_error, error, 0, __FILE__, __LINE__, line);
    CHECK_NUMBER(track.first_error_line, 2);
    CHECK_NUMBER(track.error_count, 1);
    CHECK_NUMBER(track.part_count, 2);
}

static void test_lines_with_errors(void)
{
    check_error("8", TEMPO_MISSING);
    check_error("8 3/4", TEMPO_MISSING);
    check_error("verse:", TEMPO_MISSING);
    check_error("eight 120", TEMPO_MISSING);
    check_error("8 0", TEMPO_BAD_TEMPO);
    check_error("8 2001", TEMPO_BAD_TEMPO);
    check_error("8 120bpm", TEMPO_BAD_TEMPO);
    check_error("8 60-", TEMPO_BAD_TEMPO);
    check_error("8 60-90*", TEMPO_BAD_TEMPO);
    check_error("8 60-90/0", TEMPO_BAD_TEMPO);
    check_error("2 2/4 60,70,80", TEMPO_BAD_TEMPO);
    check_error("0 60,70", TEMPO_BAD_TEMPO);
    check_error("8 0/4 120", TEMPO_BAD_METER);
    check_error("8 65/4 120", TEMPO_BAD_METER);
    check_error("8 4/0 120", TEMPO_BAD_METER);
    check_error("8 4/4 120 Xxx", TEMPO_BAD_PATTERN);
    check_error("8 4/4 120 Xxxx loud", TEMPO_BAD_VOLUME);
}

static void test_too_many_parts(void)
{
    char line[20];

    track_clear(&track);
    for (int number = 1; number <= MAX_PARTS + 5; number++) {
        strcpy(line, "1 120");
        track_add_line(&track, line, number);
    }
    CHECK_NUMBER(track.part_count, MAX_PARTS);
    CHECK_NUMBER(track.first_error, TEMPO_TOO_LONG);
    CHECK_NUMBER(track.first_error_line, MAX_PARTS + 1);
}

/* ---- moving in a track ---- */

static void check_at(const struct sequence *sequence, int part, int bar)
{
    CHECK_NUMBER(sequence->at.part, part);
    CHECK_NUMBER(sequence->at.bar, bar);
    CHECK_NUMBER(sequence->at.beat, 0);
}

static void test_seeking(void)
{
    struct sequence sequence = { .parts = track.parts, .part_count = 2 };

    read_lines("2 120\n3 100\n");
    sequence_seek(&sequence, -1);
    check_at(&sequence, 0, 0);
    sequence_seek(&sequence, 1);
    check_at(&sequence, 0, 1);
    sequence_seek(&sequence, 1);
    check_at(&sequence, 1, 0);
    sequence_seek(&sequence, -1);
    check_at(&sequence, 0, 1);
    sequence_seek_part(&sequence, -1);  /* first to this one's start */
    check_at(&sequence, 0, 0);
    sequence_seek_part(&sequence, 1);
    check_at(&sequence, 1, 0);
    sequence_seek_part(&sequence, 1);
    check_at(&sequence, 1, 0);
}

static void test_repeat(void)
{
    read_lines("1 2/4 120\n1 1/4 60");
    struct sequence sequence = {
        .parts = track.parts, .part_count = 2, .repeat = true,
    };
    CHECK(sequence_advance(&sequence));
    CHECK(sequence_advance(&sequence));
    check_at(&sequence, 1, 0);
    CHECK(sequence_advance(&sequence));
    check_at(&sequence, 0, 0);
    sequence.repeat = false;
    sequence.at.part = 1;
    CHECK(!sequence_advance(&sequence));
    check_at(&sequence, 0, 0);
}

int main(void)
{
    test_bars_and_tempo();
    test_meter();
    test_pattern_and_volume();
    test_faster_over_the_part();
    test_slower_over_the_part();
    test_faster_each_bar();
    test_faster_every_some_bars();
    test_tempo_of_each_beat();
    test_labels_and_comments();
    test_lines_with_errors();
    test_too_many_parts();
    test_seeking();
    test_repeat();
    return check_result();
}
