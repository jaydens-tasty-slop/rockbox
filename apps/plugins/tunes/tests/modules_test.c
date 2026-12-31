/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Modules: how long they take, by what their rows say, and that they are
 * played for just as long. A row is 6 ticks of 20 ms and a pattern has 64
 * rows, 7.68 s, until the song says something else. */
#include "damage.h"

#define MIDDLE_C 428            /* its period */
#define PATTERN  7680           /* ms */

static struct song_file file;
static struct song song;

/* the picture is not tested */
void pattern_draw(struct rect area, const struct channel_strip *strip,
                  const struct moment *moment)
{
    (void)area, (void)strip, (void)moment;
}

/* A song of the patterns 0, 1, ... with a note at the start of each */
static void begin(int patterns)
{
    static const uint8_t order[] = { 0, 1, 2, 3 };

    mod_begin(&file, "A song", order, patterns);
    for (int i = 0; i < patterns; i++)
        mod_cell(&file, i, 0, 0, MIDDLE_C, 0);
}

static void effect(int pattern, int row, int code)
{
    mod_cell(&file, pattern, row, 1, 0, code);
}

static void open_file(void)
{
    ui_text_id problem = app_open_song(file.bytes, file.size, &song);

    CHECK(!problem);
    if (problem)
        printf("    %s\n", ui_tr(problem));
}

/* The song says that it takes so long, and does */
static void check_length_at(int line, long milliseconds)
{
    open_file();
    check_number(song.length, milliseconds, 5, __FILE__, line, "the length");
    check_number(app_play(100000), milliseconds, 40, __FILE__, line,
                 "the time it plays");
}
#define CHECK_LENGTH(milliseconds) check_length_at(__LINE__, milliseconds)

/* ---- the song's length ---- */

static void test_length(void)
{
    begin(1);
    CHECK_LENGTH(PATTERN);
    begin(3);
    CHECK_LENGTH(3 * PATTERN);
    CHECK_TEXT(song.title, "A song");
    CHECK_NUMBER(song.channels, 4);
}

static void test_same_pattern_twice(void)
{
    static const uint8_t order[] = { 1, 0, 1, 1 };

    mod_begin(&file, "", order, 4);
    CHECK_LENGTH(4 * PATTERN);
    CHECK_TEXT(song.title, "song");             /* the file's name */
}

/* 3 ticks a row from row 32 on */
static void test_speed(void)
{
    begin(1);
    effect(0, 32, 0xf03);
    CHECK_LENGTH(PATTERN / 2 + PATTERN / 4);
}

/* 250 beats a minute are twice the usual 125 */
static void test_tempo(void)
{
    begin(2);
    effect(1, 0, 0xffa);
    CHECK_LENGTH(PATTERN + PATTERN / 2);
}

static void test_break(void)
{
    begin(2);
    effect(0, 15, 0xd00);                       /* 16 rows are played */
    CHECK_LENGTH(PATTERN / 4 + PATTERN);
    begin(2);
    effect(0, 15, 0xd32);                       /* to row 32 */
    CHECK_LENGTH(PATTERN / 4 + PATTERN / 2);
}

static void test_jump_forwards(void)
{
    begin(4);
    effect(0, 63, 0xb03);
    CHECK_LENGTH(2 * PATTERN);
}

/* A song that goes back repeats; heard once, it ends there */
static void test_jump_back_ends_the_song(void)
{
    begin(2);
    effect(1, 31, 0xb00);
    CHECK_LENGTH(PATTERN + PATTERN / 2);
}

/* Rows 8 to 15 are played once and then 3 times more */
static void test_loop_in_a_pattern(void)
{
    begin(1);
    effect(0, 8, 0xe60);
    effect(0, 15, 0xe63);
    CHECK_LENGTH(PATTERN + 3 * 8 * 120);
}

/* Each channel has loops of its own, here one inside another: rows 9 to 10
 * are played twice each time that rows 4 to 20 are */
static void test_loops_of_two_channels(void)
{
    begin(1);
    mod_cell(&file, 0, 4, 1, 0, 0xe60);
    mod_cell(&file, 0, 20, 1, 0, 0xe61);
    mod_cell(&file, 0, 9, 2, 0, 0xe60);
    mod_cell(&file, 0, 10, 2, 0, 0xe61);
    CHECK_LENGTH(PATTERN + (17 + 2 * 2) * 120);
}

/* The loop is not counted again while the row waits */
static void test_loop_and_delay_together(void)
{
    begin(1);
    effect(0, 15, 0xe61);
    mod_cell(&file, 0, 15, 2, 0, 0xee3);
    CHECK_LENGTH(PATTERN + (16 + 2 * 3) * 120);
}

/* Also when a jump or a break leads back into the same position */
static void test_a_song_heard_once_ends(void)
{
    begin(2);
    effect(1, 31, 0xb01);
    CHECK_LENGTH(PATTERN + PATTERN / 2);
    begin(2);
    effect(1, 31, 0xd10);
    CHECK_LENGTH(PATTERN + PATTERN / 2);
}

/* A jump from the first row to itself is one that trackers pass over */
static void test_jump_to_itself(void)
{
    begin(2);
    effect(0, 0, 0xb00);
    CHECK_LENGTH(2 * PATTERN);
}

/* The tempo counts from the start, though no note was played yet */
static void test_tempo_of_silence(void)
{
    static const uint8_t order[] = { 0 };

    mod_begin(&file, "", order, 1);
    effect(0, 0, 0xffa);
    CHECK_LENGTH(PATTERN / 2);
}

static void test_other_trackers(void)
{
    s3m_song(&file);
    CHECK_LENGTH(120 + 63 * 6 * 2500 / 128);
    xm_song(&file);
    CHECK_LENGTH(3 * 4 * 60);
    it_song(&file);
    CHECK_LENGTH(4 * 60);
}

static void test_songs_in_packages(void)
{
    begin(1);
    pack_song(&file, "MOD");
    CHECK_LENGTH(PATTERN);
    s3m_song(&file);
    pack_song(&file, "S3M");
    CHECK_LENGTH(120 + 63 * 6 * 2500 / 128);
    xm_song(&file);
    pack_song(&file, "XM");
    CHECK_LENGTH(3 * 4 * 60);
    it_song(&file);
    pack_song(&file, "IT");
    CHECK_LENGTH(4 * 60);
}

static int any(int below)
{
    return rand() % below;
}

/* A speed, tempo, break, jump, loop or delay */
static int any_effect(int positions)
{
    switch (any(6)) {
    case 0:  return 0xf01 + any(12);
    case 1:  return 0xf30 + any(0xc0);
    case 2:  return 0xd00 + 16 * any(6) + any(4);
    case 3:  return 0xb00 + any(positions);
    case 4:  return 0xe60 + any(4);
    default: return 0xee0 + any(5);
    }
}

/* Whatever comes together, a song lasts as long as it says */
static void test_any_song(void)
{
    uint8_t order[4] = { 2 };
    int positions = 1 + any(4);

    for (int i = 1; i < positions; i++)
        order[i] = any(3);
    mod_begin(&file, "", order, positions);
    for (int i = any(5); i > 0; i--)
        mod_cell(&file, any(3), any(64), any(4), 0, any_effect(positions));
    open_file();
    CHECK_NEAR(app_play(300000), song.length, 120);
}

/* A row that lasts 4 rows longer */
static void test_delay(void)
{
    begin(1);
    effect(0, 5, 0xee4);
    CHECK_LENGTH(PATTERN + 4 * 120);
}

/* ---- the sound ---- */

/* C has 8287 samples a second, and the wave repeats after 64 */
static void test_pitch(void)
{
    begin(1);
    open_file();
    app_play(2000);
    CHECK_NEAR(app_pitch(500), 129.5, 1);
    begin(1);
    mod_cell(&file, 0, 0, 0, MIDDLE_C / 2, 0);
    open_file();
    app_play(2000);
    CHECK_NEAR(app_pitch(500), 259, 2);
}

static void test_notes_come_at_their_time(void)
{
    static const uint8_t order[] = { 0 };

    mod_begin(&file, "", order, 1);
    mod_cell(&file, 0, 10, 0, MIDDLE_C, 0);
    mod_cell(&file, 0, 20, 0, 0, 0xc00);        /* silent */
    mod_cell(&file, 0, 40, 3, MIDDLE_C, 0);
    open_file();
    app_play(100000);
    CHECK_NEAR(app_next_sound(0), 1200, 25);
    CHECK_NUMBER(app_loudest(2500, 4700), 0);
    CHECK_NEAR(app_next_sound(2500), 4800, 25);
}

static void test_mute(void)
{
    begin(1);
    open_file();
    format->mute(0, true);
    app_play(2000);
    CHECK_NUMBER(app_loudest(100, 2000), 0);
    format->mute(0, false);
    app_play(2000);
    CHECK(app_loudest(100, 2000) > 1000);
}

/* ---- moving in the song ---- */

static void test_seeking(void)
{
    begin(4);
    effect(0, 0, 0xffa);                        /* from there twice as fast */
    open_file();
    CHECK_NEAR(song.length, 2 * PATTERN, 5);
    format->seek(5000);                         /* in the second pattern */
    CHECK_NEAR(app_moment().time, PATTERN / 2, 10);
    CHECK_NUMBER(app_moment().position, 1);
    app_play(500);
    CHECK_NUMBER(app_moment().position, 1);
    format->seek(1000000);
    CHECK_NUMBER(app_moment().position, 3);
    format->seek(0);
    CHECK_NUMBER(app_moment().time, 0);
    CHECK_NUMBER(app_moment().position, 0);
}

/* The clock of a song that repeats starts again with it */
static void test_repeating(void)
{
    format->set_loop(true);
    begin(1);
    effect(0, 8, 0xe60);
    effect(0, 15, 0xe61);                       /* 8 rows twice */
    open_file();
    app_play(PATTERN);
    CHECK_NEAR(app_moment().time, PATTERN, 60);
    app_play(960 + 1000);
    CHECK_NEAR(app_moment().time, 1000, 60);
    begin(2);
    open_file();
    app_play(2 * PATTERN + 1000);
    CHECK_NEAR(app_moment().time, 1000, 60);
    format->set_loop(false);
}

/* ---- what can't be played ---- */

static void check_problem(ui_text_id problem)
{
    ui_text_id said = app_open_song(file.bytes, file.size, &song);

    CHECK_TEXT(said ? ui_tr(said) : "nothing", ui_tr(problem));
}

static void test_no_module(void)
{
    file.size = 0;
    check_problem(TUNES_NOT_MODULE);
    put_text(&file, "This is only some text.", 3000);
    check_problem(TUNES_NOT_MODULE);
}

/* A block of a size below 0 leads back to itself */
static void test_endless_blocks(void)
{
    file.size = 0;
    put_text(&file, "OKTASONG", 8);
    put_text(&file, "NONE", 4);
    put_big(&file, -8, 4);
    put_text(&file, "", 2000);
    check_problem(TUNES_NOT_MODULE);
    file.size = 0;
    put_text(&file, "RIFF", 8);
    put_text(&file, "DSMFNONE", 8);
    put_little(&file, -8, 4);
    put_text(&file, "", 2000);
    check_problem(TUNES_NOT_MODULE);
}

static void test_too_large(void)
{
    begin(4);
    app_limit_memory(20000);
    check_problem(TUNES_TOO_LARGE);
    app_limit_memory(4 << 20);
}

/* Wherever the memory runs out the user is told, or the song plays. An echo
 * takes the most of it. */
static void test_just_too_large(void)
{
    static const uint8_t with_echo[] = { 1, 4, 3, 0, 1, 0 };
    int opened = 0, refused = 0;

    format->apply_options(with_echo);
    begin(1);
    for (size_t room = 0; room < 250000; room += 1000) {
        app_limit_memory(room);
        ui_text_id problem = app_open_song(file.bytes, file.size, &song);
        CHECK(!problem || problem == TUNES_TOO_LARGE);
        if (!problem)
            app_play(100);
        opened += !problem;
        refused += problem != 0;
    }
    CHECK(opened > 10 && refused > 10);
    app_limit_memory(4 << 20);
    format->apply_options(format->option_defaults);
}

static void test_memory_is_given_back(void)
{
    begin(2);
    open_file();
    format->close();
    size_t library = app_memory_in_use();
    for (int i = 0; i < 5; i++) {
        open_file();
        format->close();
    }
    CHECK_NUMBER(app_memory_in_use(), library);
}

static void test_damaged_files(void)
{
    begin(2);
    effect(0, 3, 0xb01);
    effect(1, 9, 0xe62);
    effect(1, 20, 0x9ff);
    effect(1, 30, 0x4ff);
    check_cut_song(&file);
    check_wrong_bytes(&file, 400);
}

int main(void)
{
    app_start(4 << 20);
    test_length();
    test_same_pattern_twice();
    test_speed();
    test_tempo();
    test_break();
    test_jump_forwards();
    test_jump_back_ends_the_song();
    test_loop_in_a_pattern();
    test_delay();
    test_loops_of_two_channels();
    test_loop_and_delay_together();
    test_a_song_heard_once_ends();
    test_jump_to_itself();
    test_tempo_of_silence();
    test_other_trackers();
    test_songs_in_packages();
    for (int i = 0; i < 600; i++)
        test_any_song();
    test_pitch();
    test_notes_come_at_their_time();
    test_mute();
    test_seeking();
    test_repeating();
    test_no_module();
    test_endless_blocks();
    test_too_large();
    test_just_too_large();
    test_memory_is_given_back();
    test_damaged_files();
    app_stop();
    CHECK_NUMBER(app_memory_in_use(), 0);
    return check_result();
}
