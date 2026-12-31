/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Good, odd and broken lyrics. All the texts are made up for this. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "support.h"
#include "../line_builder.h"

#define TEXT(literal) literal, sizeof(literal) - 1

static int32_t memory[16 * 1024];
static struct lyrics lyrics;
static struct text_reader reader;
static int failures;

static void check(bool is_right, const char *what)
{
    if (is_right)
        return;
    printf("FAILED: %s\n", what);
    failures++;
}

static void read_with(const char *text, int size, enum text_format format,
                      int memory_size, int largest_read)
{
    struct memory_file file = { text, size, .largest_read = largest_read };

    lyrics_clear(&lyrics, memory, memory_size);
    text_reader_open(&reader, memory_input(&file), TEXT_UNMARKED,
                     decode_latin1);
    parse_text(&lyrics, &reader, format);
    check_lyrics(&lyrics);
}

static void read_text(const char *text, int size, enum text_format format)
{
    read_with(text, size, format, sizeof(memory), 0);
}

/* The lyrics on one line: time|text, a break as "~", a word's start as "^",
 * a second line with "+" */
static const char *summary(void)
{
    static char text[8192];
    int length = 0;

    text[0] = '\0';
    for (int i = 0; i < lyrics.count; i++) {
        const struct lyric_line *line = &lyrics.lines[i];
        const char *mark = line->kind == LINE_BREAK ? "~"
                         : line->kind == LINE_SECOND ? "+" : "";
        length += sprintf(text + length, "%s%d%s", i ? " " : "", line->time,
                          mark);
        if (line->kind == LINE_BREAK)
            continue;
        length += sprintf(text + length, "|");
        for (int at = 0, word = 0; at <= line->length; at++) {
            for (; word < line->word_count &&
                   lyrics_words(&lyrics, line)[word].start == at; word++)
                length += sprintf(text + length, "^%d^",
                                  lyrics_words(&lyrics, line)[word].time);
            if (at < line->length)
                text[length++] = lyrics_text(&lyrics, line)[at];
        }
        text[length] = '\0';
    }
    return text;
}

static void expect(const char *what, const char *wanted)
{
    if (strcmp(summary(), wanted)) {
        printf("FAILED: %s\n  wanted %s\n  got    %s\n", what, wanted,
               summary());
        failures++;
    }
}

/* ---- .lrc ---- */

static void test_stamps(void)
{
    static const struct { const char *text; int32_t time; int length; }
    stamps[] = {
        { "[00:01]", 1000, 7 }, { "[00:01.5]", -1, 0 },
        { "[00:01.50]", 1500, 10 }, { "[00:01.505]", 1505, 11 },
        { "[1:02:03]", 62030, 9 }, { "[123:00.00]", 7380000, 11 },
        { "[1234:00.00]", -1, 0 }, { "[00:1.00]", -1, 0 },
        { "[:01.00]", -1, 0 }, { "[00:01.00", -1, 0 }, { "[", -1, 0 },
        { "[00:01.00>", -1, 0 }, { "[-1:01.00]", -1, 0 }, { "", -1, 0 },
    };

    for (unsigned i = 0; i < sizeof(stamps) / sizeof(stamps[0]); i++) {
        struct stamp stamp;
        bool found = stamp_read(stamps[i].text, strlen(stamps[i].text), '[',
                                &stamp);
        check(found == (stamps[i].time >= 0), stamps[i].text);
        if (found)
            check(stamp.time == stamps[i].time &&
                  stamp.length == stamps[i].length, stamps[i].text);
    }
}

static void test_lrc(void)
{
    read_text(TEXT("[ti:Paper Boats]\n[ar:Nobody]\n[00:01.00]One boat\r\n"
                   "[00:03.50]  Two boats  \n"), FORMAT_LRC);
    expect("simple", "1000|One boat 3500|Two boats");
    check(!strcmp(lyrics.memory + lyrics.title, "Paper Boats"), "title");
    check(!strcmp(lyrics.memory + lyrics.artist, "Nobody"), "artist");

    read_text(TEXT("[00:05.00]b\n[00:01.00][00:09.00]again\n[00:03.00]a"),
              FORMAT_LRC);
    expect("unordered, repeated, no last line end",
           "1000|again 3000|a 5000|b 9000|again");
    read_text(TEXT("[00:01.00]x\r[00:02.00]y\r"), FORMAT_LRC);
    expect("old Mac line ends", "1000|x 2000|y");
    read_text(TEXT("no stamp\n[00:0x.00]bad\n[la:en]\n[00:02.00]good\n"),
              FORMAT_LRC);
    expect("bad stamps", "2000|good");
    read_text(TEXT("just words\nand more\n"), FORMAT_LRC);
    expect("no stamps at all", "");
    read_text("", 0, FORMAT_LRC);
    expect("an empty file", "");
    read_text(TEXT("[offset:+500]\n[00:01.00]a\n[00:00.20]b\n"), FORMAT_LRC);
    expect("a positive offset is sooner", "0|b 500|a");
    read_text(TEXT("[offset: -250]\n[00:01.00]a\n"), FORMAT_LRC);
    expect("a negative one later", "1250|a");
    read_text(TEXT("[offset:99999999999999]\n[00:01.00]a\n"), FORMAT_LRC);
    expect("a silly one is nothing", "1000|a");
    read_text(TEXT("[00:02.00]sail away\n[00:02.00]segeln\n[00:04.00]b\n"),
              FORMAT_LRC);
    expect("two at a time", "2000|sail away 2000+|segeln 4000|b");
    check(lyrics_line_at(&lyrics, 2500) == 0, "the first of two is on");
    check(lyrics_following(&lyrics, 0) == 2, "what follows two");
}

static void test_words(void)
{
    read_text(TEXT("[00:01.00]<00:01.00>One <00:01.50>boat<00:02.00>\n"),
              FORMAT_LRC);
    expect("words", "1000|^0^One ^500^boat^1000^");
    read_text(TEXT("[00:01.00]One [00:01.50]boat\n"), FORMAT_LRC);
    expect("words in square brackets", "1000|^0^One ^500^boat");
    read_text(TEXT("[00:01.00][00:11.00]One <00:01.50>boat\n[00:15.00]c"),
              FORMAT_LRC);
    expect("words of a repeated line",
           "1000|^0^One ^500^boat 11000|^0^One ^500^boat 15000|c");
    read_text(TEXT("[00:01.00]a < b <3 <00:zz.00> c\n"), FORMAT_LRC);
    expect("signs that are no stamps", "1000|a < b <3 <00:zz.00> c");
    read_text(TEXT("[00:01.00]<00:01.00>whole line\n"), FORMAT_LRC);
    expect("one word is no word", "1000|whole line");
}

static void test_breaks(void)
{
    read_text(TEXT("[00:10.00]a\n[00:12.00]\n[00:30.00]b\n"), FORMAT_LRC);
    expect("marked break, and the start", "0~ 10000|a 12000~ 30000|b");
    read_text(TEXT("[00:01.00]a\n[00:02.00]\n[00:03.00]\n[00:30.00]b\n"),
              FORMAT_LRC);
    expect("two blank lines", "1000|a 2000~ 3000| 30000|b");
    read_text(TEXT("[00:01.00]a\n[00:30.00]b\n"), FORMAT_LRC);
    expect("guessed break", "1000|a 5000~ 30000|b");
    read_text(TEXT("[00:01.00]a\n[00:02.00]\n[00:04.00]b\n"), FORMAT_LRC);
    expect("a short pause", "1000|a 2000| 4000|b");
    check(lyrics_line_at(&lyrics, 2500) == 0, "a blank line is never on");
}

static void test_encodings(void)
{
    read_text(TEXT("\xEF\xBB\xBF[00:01.00]caf\xC3\xA9\n"), FORMAT_LRC);
    expect("UTF-8 with a mark", "1000|caf\xC3\xA9");
    read_text(TEXT("[00:01.00]caf\xE9\n[00:02.00]caf\xC3\xA9\n"), FORMAT_LRC);
    expect("codepage and UTF-8 lines", "1000|caf\xC3\xA9 2000|caf\xC3\xA9");
    read_text(TEXT("\xFF\xFE[\0" "0\0" "0\0:\0" "0\0" "1\0]\0\x42\x30\n\0"),
              FORMAT_LRC);
    expect("UTF-16 LE", "1000|\xE3\x81\x82");
    read_text(TEXT("\xFE\xFF\0[\0" "0\0" "0\0:\0" "0\0" "1\0]\xD8\x3D\xDE\x00"),
              FORMAT_LRC);
    expect("UTF-16 BE with a pair", "1000|\xF0\x9F\x98\x80");
    read_text(TEXT("[00:01.00]a\tb\x01" "c\x7F\n"), FORMAT_LRC);
    expect("control characters", "1000|a bc");
}

/* ---- the others ---- */

static void test_snc_and_plain(void)
{
    read_text(TEXT("\xA2\xE2" "00000150\xA2\xD0\nfirst\nstill first\n"
                   "\xA2\xE2" "00000300\xA2\xD0" "second\n"), FORMAT_SNC);
    expect(".snc", "1500|first still first 3000|second");
    read_text(TEXT("\n  \nfirst verse\n\nsecond [verse]\n\n\n"),
              FORMAT_PLAIN);
    expect("plain", "0|first verse 0| 0|second [verse]");
    check(!lyrics.is_timed, "plain text has no times");
}

static void test_long_lines(void)
{
    static char text[5000];
    int length = sprintf(text, "[00:01.00]");

    while (length < 4000)
        length += sprintf(text + length, "\xC3\xA9 ");
    length += sprintf(text + length, "\n[00:02.00]next\n");
    read_text(text, length, FORMAT_LRC);
    check(lyrics.count == 2 && lyrics.lines[0].length > 700, "long line");
    read_text(text, length, FORMAT_PLAIN);
    check(lyrics.count == 7, "a long plain line comes in parts");
}

static void test_little_memory(void)
{
    static char text[60000];
    int length = 0;

    for (int i = 0; i < 2000; i++)
        length += sprintf(text + length, "[%02d:%02d.00]line %d\n", i / 60,
                          i % 60, i);
    for (int size = 0; size < 4000; size += 4)
        read_with(text, length, FORMAT_LRC, size, 0);
    check(lyrics.is_full && lyrics.count > 80, "as much as fits");
    read_text(text, length, FORMAT_LRC);
    check(!lyrics.is_full && lyrics.count == 2000, "2000 lines");
}

/* ---- tags ---- */

static const struct tag_reading reading = { TEXT_UNMARKED, decode_latin1,
                                            26122 };

static enum tag_look read_tag(const char *tag, int size)
{
    enum tag_look look = 0;

    do {
        struct memory_file file = { .bytes = tag, .size = size };
        struct tag_file source = memory_tag_file(&file);
        lyrics_clear(&lyrics, memory, sizeof(memory));
        tag_lyrics_read(&lyrics, &reader, &source, look, &reading);
        check_lyrics(&lyrics);
    } while (!lyrics.count && ++look < TAG_LOOKS);
    return look;
}

/* What the app does with a file that doesn't fit: once more, only lines */
static void test_skipping_words(void)
{
    static const char text[] = "[00:01.00]<00:01.00>one <00:02.00>two\n"
                               "[00:03.00]<00:03.00>red <00:04.00>blue\n";
    struct memory_file file = { text, sizeof(text) - 1, .largest_read = 0 };

    read_with(text, sizeof(text) - 1, FORMAT_LRC, 60, 0);
    check(lyrics.is_full, "no room for the words");
    lyrics_clear(&lyrics, memory, 60);
    lyrics.skips_words = true;
    text_reader_open(&reader, memory_input(&file), TEXT_UNMARKED,
                     decode_latin1);
    parse_text(&lyrics, &reader, FORMAT_LRC);
    check(!lyrics.is_full && lyrics.count == 2, "room for the lines");
    check(lyrics.lines[0].word_count == 0, "without their words");
}

static void test_chorus(void)
{
    int once;

    read_text(TEXT("[00:01]la la\n[00:02]and so\n"), FORMAT_LRC);
    once = lyrics.used;
    read_text(TEXT("[00:01]la la\n[00:02]and so\n[00:03]la la\n"),
              FORMAT_LRC);
    check(lyrics.used == once && lyrics.count == 3, "a chorus is kept once");
}

/* More lines than there are sums (text_sum): two with the same one are still
 * two texts */
static void test_lines_much_alike(void)
{
    enum { COUNT = 600 };
    static char text[COUNT * 24];
    char expected[24];
    int size = 0, wrong = 0;

    for (int i = 0; i < COUNT; i++)
        size += sprintf(text + size, "[%02d:%02d.00]line %03d\n", i / 60, i % 60,
                        i);
    read_text(text, size, FORMAT_LRC);
    for (int i = 0; i < lyrics.count; i++) {
        sprintf(expected, "line %03d", i);
        wrong += strcmp(lyrics_text(&lyrics, &lyrics.lines[i]), expected) != 0;
    }
    check(lyrics.count == COUNT && wrong == 0, "lines much alike stay apart");
}

static void test_tags(void)
{
    check(read_tag(TEXT("ID3\3\0\0\0\0\0\x3E"
                        "TIT2\0\0\0\3\0\0\0ab"
                        "SYLT\0\0\0\x23\0\0\0eng\2\1d\0"
                        "One\0\0\0\3\xE8 boat\0\0\0\5\xDC\nTwo\0\0\0\x0B\xB8"
                        "\0\0\0")) == TAG_TIMED_WORDS, "SYLT look");
    expect("SYLT with words", "1000|^0^One^500^ boat 3000|Two");
    check(read_tag(TEXT("ID3\3\0\0\0\0\0\x30"
                        "SYLT\0\0\0\x18\0\0\0eng\2\1\0"
                        "One\0\0\0\3\xE8Two\0\0\0\x0B\xB8"
                        "\0\0\0\0\0\0\0\0\0\0\0\0\0\0")) == TAG_TIMED_LINES,
          "SYLT look");
    expect("SYLT with lines", "1000|One 3000|Two");
    check(read_tag(TEXT("ID3\4\0\0\0\0\0\x23"
                        "USLT\0\0\0\x19\0\0\3engd\0"
                        "[00:01.00]a\n[00:02]")) == TAG_TEXT_WITH_STAMPS,
          "USLT look");
    expect("USLT with stamps", "1000|a 2000|");
    check(read_tag(TEXT("ID3\3\0\x80\0\0\0\x23"
                        "USLT\0\0\0\x18\0\0\1eng\xFF\0\xFE\0\0\xFF\0\xFE"
                        "a\0\n\0b\0\n\0\0c\0d")) == TAG_PLAIN_TEXT,
          "unsynchronized look");
    check(!strncmp(summary(), "0|a 0|b", 7), "unsynchronized UTF-16");
    read_tag(TEXT("ID3\2\0\0\0\0\0\x12ULT\0\0\x0C\0eng\0one\ntwo"));
    expect("version 2.2", "0|one 0|two");
    check(read_tag(TEXT("ID3\3\0\0\0\0\0\x0AUSLT\x7F\xFF\xFF\xFF\0\0")) ==
          TAG_LOOKS, "a frame longer than the file");
}

/* ---- writing ---- */

static char written[70000];

static void retime(const char *what, const char *text, int size,
                   enum text_format format, int later, const char *wanted)
{
    struct memory_file file = { .bytes = text, .size = size };
    struct memory_output output = { written, 0, sizeof(written) - 1 };
    struct text_output writer = memory_output(&output);

    text_reader_open(&reader, memory_input(&file), TEXT_UNMARKED,
                     decode_latin1);
    check(retime_file(&lyrics, later, &reader, format, &writer), what);
    written[output.size] = '\0';
    if (strcmp(written, wanted)) {
        printf("FAILED: %s\n  wanted %s\n  got    %s\n", what, wanted,
               written);
        failures++;
    }
}

static void test_retiming(void)
{
    static const char song[] =
        "[ti:x]\r\n[offset:500]\r\n# kept\r\n"
        "[00:03.00][00:09.000]a <00:03.50>b <3\r\n[00:01.00]\xE9";
    static const char snc[] = "\xA2\xE2" "01000150\xA2\xD0\nfirst\n";

    read_text(TEXT(song), FORMAT_LRC);
    retime("the offset goes into the stamps", TEXT(song), FORMAT_LRC, 100,
           "[ti:x]\r\n# kept\r\n"
           "[00:02.60][00:08.600]a <00:03.10>b <3\r\n[00:00.60]\xE9");
    lyrics.lines[0].time = 1500;
    retime("one line by itself", TEXT(song), FORMAT_LRC, 0,
           "[ti:x]\r\n# kept\r\n"
           "[00:02.50][00:08.500]a <00:03.00>b <3\r\n[00:01.50]\xE9");
    read_text(TEXT(snc), FORMAT_SNC);
    retime(".snc", TEXT(snc), FORMAT_SNC, -1000,
           "\xA2\xE2" "01000050\xA2\xD0\nfirst\n");
}

static void test_new_file(void)
{
    struct memory_output output = { written, 0, sizeof(written) - 1 };
    struct text_output writer = memory_output(&output);

    read_text(TEXT("[00:01.00]One <00:01.50>boat<00:02.00>\n[00:02.00]\n"
                   "[00:20.00]Two"), FORMAT_LRC);
    check(write_lrc_file(&lyrics, 0, "Boats", NULL, &writer), "new file");
    written[output.size] = '\0';
    check(!strcmp(written, "\xEF\xBB\xBF[ti:Boats]\n"
                  "[00:01.00]<00:01.00>One <00:01.50>boat<00:02.00>\n"
                  "[00:02.00]\n[00:20.00]Two\n"), "what is in it");
}

static void test_spreading(void)
{
    static const int32_t expected[] = { 2500, 5000, 5000, 5000, 10000, 13333 };

    read_text(TEXT("a\nb\nc\nd\ne\nf\n"), FORMAT_PLAIN);
    for (int i = 0; i < lyrics.count; i++)
        lyrics.lines[i].time = TIME_UNKNOWN;
    lyrics.lines[1].time = 5000;
    lyrics.lines[3].time = 5000;        /* c is between two equal ones */
    lyrics.lines[4].time = 10000;
    lyrics_spread_times(&lyrics, 16666);
    check(lyrics.count == 6, "lines to spread");
    for (int i = 0; i < lyrics.count; i++)
        check(lyrics.lines[i].time == expected[i], "spread times");
}

int main(void)
{
    static struct line_builder builder_memory;

    builder = &builder_memory;
    test_stamps();
    test_lrc();
    test_words();
    test_breaks();
    test_encodings();
    test_snc_and_plain();
    test_long_lines();
    test_little_memory();
    test_skipping_words();
    test_chorus();
    test_lines_much_alike();
    test_tags();
    test_retiming();
    test_new_file();
    test_spreading();
    puts(failures ? "some tests failed" : "all tests passed");
    return failures != 0;
}
