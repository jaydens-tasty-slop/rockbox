/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Frequencies as notes and cents, their names, and what the screen follows.
 * The frequencies are from tables of equal temperament. */
#include "../../testing/check.h"
#include "../follower.h"
#include "../notes.h"

static const char *name_of(int note, bool flats)
{
    static char text[8];

    note_text(note, flats, text, sizeof(text));
    return text;
}

/* ---- frequencies ---- */

static void test_known_notes(void)
{
    static const struct { const char *name; int note, millihertz; } notes[] = {
        { "A0", 21, 27500 }, { "B0", 23, 30868 }, { "E1", 28, 41203 },
        { "E2", 40, 82407 }, { "A2", 45, 110000 }, { "D3", 50, 146832 },
        { "G3", 55, 195998 }, { "B3", 59, 246942 }, { "C4", 60, 261626 },
        { "E4", 64, 329628 }, { "A4", 69, 440000 }, { "E5", 76, 659255 },
        { "C8", 108, 4186009 },
    };

    for (unsigned i = 0; i < sizeof(notes) / sizeof(notes[0]); i++) {
        CHECK_NEAR(millihertz_of_note(notes[i].note, 440),
                   notes[i].millihertz, 1);
        CHECK_NEAR(pitch_from_millihertz(notes[i].millihertz, 440),
                   notes[i].note * 1000, 1);
        CHECK_TEXT(name_of(notes[i].note, false), notes[i].name);
    }
}

static void test_other_references(void)
{
    CHECK_NUMBER(millihertz_of_note(69, 415), 415000);
    CHECK_NUMBER(millihertz_of_note(57, 466), 233000);
    CHECK_NUMBER(pitch_from_millihertz(432000, 432), 69000);
    /* an A of 440 where 442 is meant is 7.85 cents flat */
    CHECK_NEAR(pitch_from_millihertz(440000, 442), 69000 - 78.5, 1);
    CHECK_NEAR(pitch_from_millihertz(440000, 415), 69000 + 1012.7, 1);
    CHECK_NEAR(pitch_from_millihertz(440000, 466), 69000 - 994.0, 1);
}

static void test_there_and_back(void)
{
    for (int reference = 415; reference <= 466; reference++)
        for (int note = 21; note <= 108; note++)
            CHECK_NEAR(pitch_from_millihertz(
                           millihertz_of_note(note, reference), reference),
                       note * 1000, 1);
}

static void test_names(void)
{
    CHECK_TEXT(name_of(61, false), "C#4");
    CHECK_TEXT(name_of(61, true), "Db4");
    CHECK_TEXT(name_of(70, false), "A#4");
    CHECK_TEXT(name_of(70, true), "Bb4");
    CHECK_TEXT(name_of(64, true), "E4");
    CHECK_TEXT(name_of(71, false), "B4");
    CHECK_TEXT(name_of(72, true), "C5");
}

static void test_strings(void)
{
    static const char *const guitar[] = { "E2", "A2", "D3", "G3", "B3", "E4" };
    const struct instrument *instrument = &instruments[1];

    CHECK_NUMBER(string_count(instrument), 6);
    CHECK_NUMBER(string_count(&instruments[0]), 0);
    for (int i = 0; i < 6; i++)
        CHECK_TEXT(name_of(instrument->strings[i], false), guitar[i]);
    CHECK_NUMBER(nearest_string(instrument, 30000), 0);
    CHECK_NUMBER(nearest_string(instrument, 42499), 0);
    CHECK_NUMBER(nearest_string(instrument, 42501), 1);
    CHECK_NUMBER(nearest_string(instrument, 90000), 5);
}

/* ---- what is shown ---- */

static void hear(int pitch, int times)
{
    for (int i = 0; i < times; i++)
        follower_hear(pitch, 0, NO_NOTE);
}

static void test_shown_after_two_readings(void)
{
    follower_reset();
    CHECK_NUMBER(reading.note, NO_NOTE);
    hear(69100, 1);
    CHECK_NUMBER(reading.note, NO_NOTE);
    hear(69100, 1);
    CHECK_NUMBER(reading.note, 69);
    CHECK_NUMBER(reading.off, 100);
    CHECK(reading.sounding);
}

static void test_one_wrong_reading_is_not_shown(void)
{
    follower_reset();
    hear(45050, 5);
    hear(46000, 1);
    CHECK_NUMBER(reading.note, 45);
    CHECK_NUMBER(reading.off, 50);
    hear(57050, 1);                     /* an octave up */
    CHECK_NUMBER(reading.note, 45);
}

static void test_note_between_two_does_not_flicker(void)
{
    follower_reset();
    hear(69480, 5);
    CHECK_NUMBER(reading.note, 69);
    hear(69550, 5);
    CHECK_NUMBER(reading.note, 69);
    CHECK_NUMBER(reading.off, 550);
    hear(69610, 5);
    CHECK_NUMBER(reading.note, 70);
    CHECK_NUMBER(reading.off, -390);
    hear(69450, 5);
    CHECK_NUMBER(reading.note, 70);
}

static void test_in_tune(void)
{
    follower_reset();
    hear(45025, 4);
    CHECK(!reading.in_tune);
    hear(45025, 1);
    CHECK(reading.in_tune);
    hear(45045, 5);                     /* 4.5 cents: it was right before */
    CHECK(reading.in_tune);
    hear(45060, 5);
    CHECK(!reading.in_tune);
    hear(45045, 20);
    CHECK(!reading.in_tune);
}

static void test_wanted_string(void)
{
    follower_reset();
    for (int i = 0; i < 5; i++)
        follower_hear(43000, 98000, 40);
    CHECK_NUMBER(reading.note, 40);
    CHECK_NUMBER(reading.off, 3000);
    CHECK_NUMBER(reading.millihertz, 98000);
}

static void test_silence_ends_it(void)
{
    follower_reset();
    hear(45000, 6);
    for (int i = 0; i < 3; i++)
        follower_miss();
    CHECK(reading.sounding);
    follower_miss();
    CHECK(!reading.sounding);
    CHECK_NUMBER(reading.note, 45);     /* the last one heard */
    hear(50000, 2);
    CHECK_NUMBER(reading.note, 50);
}

int main(void)
{
    test_known_notes();
    test_other_references();
    test_there_and_back();
    test_names();
    test_strings();
    test_shown_after_two_readings();
    test_one_wrong_reading_is_not_shown();
    test_note_between_two_does_not_flicker();
    test_in_tune();
    test_wanted_string();
    test_silence_ends_it();
    return check_result();
}
