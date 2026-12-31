/* SPDX-License-Identifier: GPL-2.0-or-later */
/* MIDI files: when their notes are heard and how high, how long the song
 * takes, and what becomes of damaged ones. Most have 480 ticks a beat, and a
 * beat takes half a second until the file says something else. */
#include "damage.h"
#include "../notes/midi.h"
#include <time.h>

#define NOTE_ON     0x90
#define NOTE_OFF    0x80
#define CONTROL     0xb0
#define PROGRAM     0xc0
#define DRUMS       9
#define PAN         10
#define PEDAL       64
#define TITLE       3
#define LYRIC       5
#define PLENTY      (4 << 20)       /* bytes of memory */

static struct song_file file;
static struct song song;

/* the picture is not tested */
void falling_draw(struct rect area, const struct channel_strip *strip,
                  const struct moment *moment)
{
    (void)area, (void)strip, (void)moment;
}

static void begin(void)
{
    midi_begin(&file, 1, 480);
    midi_track(&file);
}

static void note(int wait, int key, int length)
{
    midi_event(&file, wait, NOTE_ON, key, 100);
    midi_event(&file, length, NOTE_OFF, key, 0);
}

static void open_file(void)
{
    ui_text_id problem = app_open_song(file.bytes, file.size, &song);

    CHECK(!problem);
    if (problem)
        printf("    %s\n", ui_tr(problem));
}

static void end_and_open(void)
{
    midi_end_track(&file);
    open_file();
}

/* ---- the song's length ---- */

static void test_length(void)
{
    begin();
    note(0, 60, 480);
    note(480, 62, 960);
    end_and_open();
    CHECK_NEAR(song.length, 2000, 1);
    CHECK_NUMBER(song.channels, 1);
    CHECK_TEXT(song.kind, "2 notes");
    /* the last note fades away after it */
    CHECK_NEAR(app_play(60000), 2000 + 250, 250);
}

/* 1 beat of 0.5 s, 2 of 1 s, 4 of 0.25 s */
static void test_tempo_changes(void)
{
    begin();
    midi_tempo(&file, 480, 1000000);
    midi_tempo(&file, 960, 250000);
    note(0, 60, 1920);
    end_and_open();
    CHECK_NEAR(song.length, 500 + 2000 + 1000, 1);
}

/* The first track has the tempo and the second the notes */
static void test_tempo_is_for_all_tracks(void)
{
    midi_begin(&file, 2, 96);
    midi_track(&file);
    midi_tempo(&file, 0, 1000000);
    midi_tempo(&file, 96, 2000000);
    midi_end_track(&file);
    midi_track(&file);
    note(0, 60, 192);
    midi_end_track(&file);
    open_file();
    CHECK_NEAR(song.length, 1000 + 2000, 1);
}

/* 25 pictures a second and 40 ticks in each: a tick is a millisecond, and the
 * tempo means nothing */
static void test_time_of_films(void)
{
    midi_begin(&file, 1, 0xe728);
    midi_track(&file);
    midi_tempo(&file, 0, 300000);           /* means nothing here */
    note(0, 60, 1500);
    end_and_open();
    CHECK_NEAR(song.length, 1500, 1);
}

static void test_long_silence_is_cut_short(void)
{
    begin();
    note(0, 60, 480);
    note(960 * 600, 60, 480);           /* ten minutes later */
    end_and_open();
    CHECK_NEAR(song.length, 500 + 60000 + 500, 2);
}

/* ---- when notes are heard ---- */

static void test_notes_come_at_their_time(void)
{
    begin();
    for (int i = 0; i < 20; i++)
        note(i ? 480 : 0, 60, 480);
    end_and_open();
    app_play(60000);
    for (int i = 0; i < 20; i++)
        CHECK_NEAR(app_next_sound(1000 * i - 100), 1000 * i, 8);
}

/* A tick is 5.0607 ms here, which is no whole number of anything: after 50 s
 * nothing is late */
static void test_no_drift(void)
{
    midi_begin(&file, 1, 96);
    midi_track(&file);
    midi_tempo(&file, 0, 485830);
    for (int i = 0; i < 52; i++)
        note(i ? 96 : 0, 60, 96);
    end_and_open();
    app_play(60000);
    CHECK_NEAR(app_next_sound(51 * 971.66 - 200), 51 * 971.66, 8);
}

/* ---- how high they are ---- */

static double heard_pitch(int key)
{
    begin();
    note(0, key, 480);
    end_and_open();
    app_play(1000);
    return app_pitch(200);
}

static void test_pitch(void)
{
    CHECK_NEAR(heard_pitch(69), 440, 3);
    CHECK_NEAR(heard_pitch(57), 220, 1.5);
    CHECK_NEAR(heard_pitch(60), 261.6, 1.6);
    CHECK_NEAR(heard_pitch(81), 880, 9);
}

/* The wheel's full way is two semitones */
static void test_pitch_wheel(void)
{
    begin();
    midi_event(&file, 0, 0xe0, 127, 127);
    note(0, 69, 480);
    end_and_open();
    app_play(1000);
    CHECK_NEAR(app_pitch(200), 493.9, 5);
}

/* ---- what a note is ---- */

static void test_loudness_0_ends_a_note(void)
{
    begin();
    midi_event(&file, 0, NOTE_ON, 60, 100);
    put_text(&file, "\x83\x60\x3c", 4);     /* 480 ticks; the same status */
    note(1920, 60, 480);
    end_and_open();
    CHECK_TEXT(song.kind, "2 notes");
    CHECK_NEAR(song.length, 500 + 2000 + 500, 1);
    app_play(3000);
    CHECK(app_loudest(100, 400) > 1000);
    CHECK_NUMBER(app_loudest(1900, 2400), 0);
}

static void test_pedal_holds_notes(void)
{
    begin();
    midi_event(&file, 0, PROGRAM | 0, 19, -1);  /* an organ doesn't fade */
    midi_event(&file, 0, CONTROL, PEDAL, 127);
    note(0, 60, 240);
    midi_event(&file, 1680, CONTROL, PEDAL, 0);
    note(960, 60, 240);
    end_and_open();
    app_play(4000);
    CHECK(app_loudest(1500, 1900) > 1000);
    CHECK_NUMBER(app_loudest(2700, 2950), 0);
}

static void test_drums_and_mute(void)
{
    begin();
    midi_event(&file, 0, NOTE_ON | DRUMS, 38, 100);
    note(960, 60, 480);
    end_and_open();
    CHECK_NUMBER(song.channels, 2);
    format->mute(0, true);
    app_play(2000);
    CHECK(app_loudest(0, 300) > 1000);
    CHECK_NUMBER(app_loudest(1000, 2000), 0);
}

/* A track ends where its ticks are more than a number holds: they would
 * begin again and what follows be out of order */
static void test_too_many_ticks(void)
{
    begin();
    note(0, 60, 480);
    for (int i = 0; i < 17; i++)
        midi_event(&file, 0x0fffffff, PROGRAM, 0, -1);
    note(480, 60, 480);
    end_and_open();
    CHECK_NUMBER(atoi(song.kind), 1);
}

static void test_title_and_words(void)
{
    char words[100];

    begin();
    midi_text(&file, 0, TITLE, "  A Song\xe9 ");
    midi_text(&file, 0, LYRIC, "La ");
    midi_text(&file, 480, LYRIC, "la,");
    midi_text(&file, 480, LYRIC, "/lo");
    note(0, 60, 480);
    end_and_open();
    CHECK_TEXT(song.title, "  A Song\xc3\xa9");
    CHECK(format->pages[2].write(words, sizeof(words)));
    CHECK_TEXT(words, "La la,\nlo");
}

/* ---- moving in the song ---- */

static void test_seeking(void)
{
    begin();
    for (int i = 0; i < 20; i++)
        note(i ? 480 : 0, 60 + i, 480);
    end_and_open();
    format->seek(10000);
    CHECK_NEAR(app_moment().time, 10000, 2);
    CHECK_NEAR(app_play(60000), 9500 + 250, 260);
    CHECK_NEAR(app_next_sound(0), 0, 8);
    CHECK_NEAR(app_pitch(200), 466.2, 4);       /* the eleventh */
    CHECK_NEAR(app_next_sound(900), 1000, 8);
    format->seek(0);
    CHECK_NUMBER(app_moment().time, 0);
    format->seek(1000000);
    CHECK(app_play(60000) < 500);
}

/* A drum and a note from before the place are not heard there */
static void test_seeking_past_notes(void)
{
    begin();
    midi_event(&file, 0, NOTE_ON | DRUMS, 38, 100);
    note(0, 60, 480);
    note(960, 60, 480);
    end_and_open();
    format->seek(1000);
    app_play(2000);
    CHECK_NUMBER(app_loudest(0, 480), 0);
    CHECK_NEAR(app_next_sound(0), 500, 8);
}

/* A note, 100 s and another; a tick is 2.5 us */
static void test_seeking_over_many_ticks(void)
{
    midi_begin(&file, 1, 32000);
    midi_track(&file);
    midi_tempo(&file, 0, 80000);
    note(0, 60, 400000);
    for (int i = 0; i < 2; i++)
        midi_event(&file, 20000000, PROGRAM, 0, -1);
    note(0, 72, 400000);
    end_and_open();
    clock_t begun = clock();
    for (int i = 0; i < 100; i++)
        format->seek(100900);
    CHECK((clock() - begun) / CLOCKS_PER_SEC < 5);
    CHECK_NEAR(app_moment().time, 100900, 1);
    app_play(2000);
    CHECK_NEAR(app_next_sound(0), 100, 8);
}

static void test_seeking_over_tempo_changes(void)
{
    begin();
    midi_tempo(&file, 960, 2000000);            /* after a second */
    note(480, 60, 480);                         /* at 3 s */
    note(480, 72, 480);                         /* at 7 s */
    end_and_open();
    CHECK_NEAR(song.length, 9000, 1);
    format->seek(6000);
    CHECK_NEAR(app_moment().time, 6000, 5);
    app_play(2000);
    CHECK_NEAR(app_next_sound(900), 1000, 10);
}

static void test_repeating(void)
{
    begin();
    note(0, 60, 480);
    end_and_open();
    format->set_loop(true);
    CHECK(app_play(10000) >= 10000);
    CHECK(app_loudest(9000, 10000) > 1000);
    format->set_loop(false);
}

/* ---- what can't be played ---- */

static void check_problem(ui_text_id problem)
{
    ui_text_id said = app_open_song(file.bytes, file.size, &song);

    CHECK_TEXT(said ? ui_tr(said) : "nothing", ui_tr(problem));
}

static void test_no_music(void)
{
    file.size = 0;
    check_problem(TUNES_NOT_MIDI);
    put_text(&file, "This is only some text, and not even much of it.", 48);
    check_problem(TUNES_NOT_MIDI);
    begin();
    midi_end_track(&file);
    check_problem(TUNES_NO_NOTES);
}

static void make_large_song(void)
{
    begin();
    for (int i = 0; i < 10000; i++)
        note(10, 36 + i % 48, 10);
    midi_end_track(&file);
}

static void use_memory(size_t size)
{
    app_stop();
    app_start(size);
}

static void test_too_large(void)
{
    use_memory(50000);
    make_large_song();
    check_problem(TUNES_TOO_LARGE);
    use_memory(PLENTY);
}

/* ---- little memory ---- */

/* A chord and a drum every eighth, in turn by one of so many instruments,
 * each over five octaves */
static void make_band(int programs, int eighths)
{
    static const uint8_t drums[] = { 36, 42, 38, 46, 49, 51, 45, 39 };

    begin();
    for (int i = 0; i < MIN(programs, 15); i++)
        midi_event(&file, 0, PROGRAM | (i < DRUMS ? i : i + 1), i * 8, -1);
    for (int i = 0; i < eighths; i++) {
        int player = i % MIN(programs, 15);
        int channel = player < DRUMS ? player : player + 1;
        int key = 36 + i * 7 % 60;

        /* the last program has no channel of its own */
        if (programs > 15 && i == eighths / 2)
            midi_event(&file, 0, PROGRAM, 127, -1);
        midi_event(&file, 0, NOTE_ON | DRUMS, drums[i % 8], 100);
        for (int note = 0; note < 3; note++)
            midi_event(&file, 0, NOTE_ON | channel, key + 4 * note, 80);
        for (int note = 0; note < 3; note++)
            midi_event(&file, note ? 0 : 240, NOTE_OFF | channel,
                       key + 4 * note, 0);
    }
    midi_end_track(&file);
}

static void check_band_plays(size_t memory, int programs, int eighths)
{
    use_memory(memory);
    make_band(programs, eighths);
    open_file();
    CHECK_NUMBER(song.channels, MIN(programs, 15) + 1);
    app_play(20000);
    for (int i = 0; i < 80; i++)
        CHECK(app_loudest(i * 250 + 20, i * 250 + 230) > 300);
    use_memory(PLENTY);
}

/* What a TS28 has for songs, and what a YP3 would have */
#define TS28_MEMORY 575200
#define YP3_MEMORY  133408

static void test_many_instruments(void)
{
    check_band_plays(TS28_MEMORY, 12, 2500);
    check_band_plays(TS28_MEMORY, 16, 2500);
    check_band_plays(YP3_MEMORY, 4, 2500);
    check_band_plays(YP3_MEMORY, 12, 2500);
    check_band_plays(YP3_MEMORY, 16, 2500);
    check_band_plays(YP3_MEMORY - 60000, 16, 700);
}

/* Not even one wave for each instrument has a wrong pitch */
static void test_pitch_with_little_memory(void)
{
    for (size_t memory = 3000; memory < 30000; memory += 1000) {
        use_memory(memory);
        CHECK_NEAR(heard_pitch(45), 110, 1.5);
        CHECK_NEAR(heard_pitch(69), 440, 4);
        CHECK_NEAR(heard_pitch(93), 1760, 50);
    }
    use_memory(PLENTY);
}

static uint32_t sum_of_sound(size_t memory)
{
    uint32_t sum = 0;

    use_memory(memory);
    open_file();
    app_play(10000);
    for (int i = 0; i < 10 * TEST_RATE; i++)
        sum = sum * 31 + app_sound[i];
    return sum;
}

/* A song that has room for the best sounds has the same ones with more */
static void test_more_than_enough_changes_nothing(void)
{
    uint32_t sum;

    make_band(3, 40);
    sum = sum_of_sound(PLENTY);
    CHECK(sum_of_sound(PLENTY / 2) == sum);
    CHECK(sum_of_sound(TS28_MEMORY) == sum);
    CHECK(sum_of_sound(YP3_MEMORY) != sum);
    use_memory(PLENTY);
}

/* ---- the notes that the picture shows ---- */

/* Of those that start from now until the top of the picture, how many */
static int notes_ahead(void)
{
    long now = app_moment().time;
    int count = 0;

    for (int i = midi_file_first_note(); i < midi_file_notes_read(); i++) {
        long start = midi_file_note(i)->start;

        count += start >= now && start < now + PICTURE_TIME;
    }
    return count;
}

static void test_notes_ahead_are_known(void)
{
    begin();
    for (int i = 0; i < 3000; i++)
        note(i ? 48 : 0, 60 + i % 12, 48);      /* one in 100 ms */
    end_and_open();
    CHECK_NEAR(notes_ahead(), 26, 1);
    app_play(2000);
    CHECK_NEAR(notes_ahead(), 26, 1);
    format->seek(200000);
    CHECK_NEAR(notes_ahead(), 26, 1);
    CHECK_NUMBER(midi_file_note(2005)->start, 200500);
    CHECK_NUMBER(midi_file_note(2005)->length, 50);
    CHECK_NUMBER(midi_file_note(2005)->key, 61);
    format->seek(0);
    CHECK_NUMBER(midi_file_first_note(), 0);
    CHECK_NEAR(notes_ahead(), 26, 1);
}

/* It is as long as it can be until its end is read, which is far behind */
static void test_long_note(void)
{
    begin();
    midi_event(&file, 0, NOTE_ON, 60, 100);
    for (int i = 0; i < 480; i++)
        midi_event(&file, 20, CONTROL, PAN, i % 127);
    midi_event(&file, 0, NOTE_OFF, 60, 0);          /* after 10 s */
    end_and_open();
    CHECK(midi_file_note(0)->length > 10000);
    app_play(8000);
    CHECK_NUMBER(midi_file_note(0)->length, 10000);
}

/* More at once than are kept: each is still there when it is heard */
static void test_very_many_notes(void)
{
    begin();
    for (int i = 0; i < 5000; i++)
        midi_event(&file, i % 5 == 0, NOTE_ON | DRUMS, 35 + i % 40, 100);
    midi_end_track(&file);
    open_file();
    CHECK_NUMBER(song.length, 1041);
    CHECK_TEXT(song.kind, "5000 notes");
    while (app_play(20) >= 20) {
        long now = app_moment().time;

        CHECK((long)midi_file_note(midi_file_first_note())->start <= now);
    }
    CHECK_NUMBER(midi_file_notes_read(), 5000);
}

static void make_song_with_everything(void)
{
    midi_begin(&file, 2, 480);
    midi_track(&file);
    midi_text(&file, 0, TITLE, "Everything");
    midi_tempo(&file, 0, 400000);
    midi_text(&file, 100, LYRIC, "La");
    midi_tempo(&file, 1000, 300000);
    midi_end_track(&file);
    midi_track(&file);
    midi_event(&file, 0, PROGRAM, 40, -1);
    midi_event(&file, 0, CONTROL, PEDAL, 127);
    midi_event(&file, 0, CONTROL, 101, 0);
    midi_event(&file, 0, CONTROL, 100, 0);
    midi_event(&file, 0, CONTROL, 6, 12);
    note(0, 60, 240);
    midi_event(&file, 0, 0xe0, 0, 100);
    midi_event(&file, 0, NOTE_ON | DRUMS, 38, 100);
    note(0, 64, 240);
    midi_event(&file, 0, CONTROL, PEDAL, 0);
    midi_event(&file, 0, CONTROL, 11, 50);
    note(100, 100, 1);
    midi_event(&file, 0, CONTROL, 123, 0);
    midi_end_track(&file);
}

static void test_damaged_files(void)
{
    make_song_with_everything();
    check_cut_song(&file);
    check_wrong_bytes(&file, 400);
}

int main(void)
{
    app_start(PLENTY);
    test_length();
    test_tempo_changes();
    test_tempo_is_for_all_tracks();
    test_time_of_films();
    test_long_silence_is_cut_short();
    test_notes_come_at_their_time();
    test_no_drift();
    test_pitch();
    test_pitch_wheel();
    test_loudness_0_ends_a_note();
    test_pedal_holds_notes();
    test_drums_and_mute();
    test_too_many_ticks();
    test_title_and_words();
    test_seeking();
    test_seeking_past_notes();
    test_seeking_over_many_ticks();
    test_seeking_over_tempo_changes();
    test_repeating();
    test_no_music();
    test_too_large();
    test_many_instruments();
    test_pitch_with_little_memory();
    test_more_than_enough_changes_nothing();
    test_notes_ahead_are_known();
    test_long_note();
    test_very_many_notes();
    test_damaged_files();
    app_stop();
    return check_result();
}
