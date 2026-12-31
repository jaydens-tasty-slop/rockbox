/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Changes good lyrics at random and reads them, for some seconds. The
 * compiler's checks (see the Makefile) stop it at the first wrong access.
 *   lyrics_fuzz SECONDS [SEED] */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "support.h"
#include "../line_builder.h"

#define MAX_INPUT 6000
#define SEED(literal) { literal, sizeof(literal) - 1 }

static const struct { const char *text; int size; } seeds[] = {
    SEED("[ti:Paper Boats]\n[ar:Nobody]\n[offset:+250]\n[00:01.00]One boat\n"
         "[00:03.50][01:03.500]Two <00:04.00>boats<00:05.00>\r\n"
         "[00:20.00]\n[00:40.00]Three\n[00:40.00]Drei"),
    SEED("\xFF\xFE[\0" "0\0" "0\0:\0" "0\0" "1\0]\0\x42\x30\n\0\x3D\xD8\0\xDE"),
    SEED("\xFE\xFF\0[\0" "0\0" "0\0:\0" "0\0" "1\0]\xD8\x3D\xDE\0"),
    SEED("\xA2\xE2" "00000150\xA2\xD0\nfirst\nstill\n"
         "\xA2\xE2" "00000300\xA2\xD0" "second\n"),
    SEED("first verse\n\nsecond [verse]\n\tthird caf\xE9 caf\xC3\xA9\n\n\n"),
    SEED("ID3\3\0\0\0\0\0\x3E" "TIT2\0\0\0\3\0\0\0ab"
         "SYLT\0\0\0\x23\0\0\0eng\2\1d\0"
         "One\0\0\0\3\xE8 boat\0\0\0\5\xDC\nTwo\0\0\0\x0B\xB8\0\0\0"),
    SEED("ID3\3\0\x80\0\0\0\x23" "USLT\0\0\0\x18\0\0\1eng\xFF\0\xFE\0\0"
         "\xFF\0\xFE" "a\0\n\0b\0\n\0\0c\0d"),
    SEED("ID3\4\0\x40\0\0\0\x30\0\0\0\6\1\0"
         "USLT\0\0\0\x1E\0\3\3engd\0[00:01.00]a\n[00:02]b\xFF\0\xFF"),
    SEED("ID3\2\0\0\0\0\0\x12ULT\0\0\x0C\0eng\0one\ntwo"),
};

static const char *const pieces[] = {
    "[00:01.00]", "<00:02.00>", "[99:99.99]", "[999:59.999]", "\r", "\n",
    "\r\n", "[offset:-99999]", "[", "<", "]", ">", ":", "\xEF\xBB\xBF",
    "\xFF\xFE", "\xF0\x9F", "SYLT", "USLT", "ID3", "\xFF", "    ",
};

static char input[MAX_INPUT];
static int input_size;
static int32_t memory[16 * 1024];

static int below(int limit)
{
    return limit > 0 ? rand() % limit : 0;
}

static void insert(const char *bytes, int size)
{
    int at = below(input_size + 1);

    if (input_size + size > MAX_INPUT)
        return;
    memmove(input + at + size, input + at, input_size - at);
    memcpy(input + at, bytes, size);
    input_size += size;
}

static void change_once(void)
{
    char part[200];
    int size = below(sizeof(part)), at = below(input_size - size);
    char byte = rand();

    switch (below(6)) {
    case 0:
        if (input_size)
            input[below(input_size)] = byte;
        break;
    case 1:
        insert(&byte, 1);
        break;
    case 2: {
        const char *piece = pieces[below(sizeof(pieces) / sizeof(*pieces))];
        insert(piece, strlen(piece));
        break;
    }
    case 3:                             /* a part once more, or often */
        if (size > input_size)
            break;
        memcpy(part, input + at, size);
        for (int i = below(8); i >= 0; i--)
            insert(part, size);
        break;
    case 4:
        if (size > input_size)
            break;
        memmove(input + at, input + at + size, input_size - at - size);
        input_size -= size;
        break;
    default:
        input_size = below(8) ? input_size : below(input_size + 1);
        break;
    }
}

static struct text_reader reader;
static struct lyrics lyrics;

static void open_reader(struct memory_file *file, int largest_read)
{
    /* a copy of just its size, for the compiler's checks */
    *file = (struct memory_file){ .bytes = input, .size = input_size,
                                  .largest_read = largest_read };
    text_reader_open(&reader, memory_input(file),
                     below(4) ? TEXT_UNMARKED : TEXT_CODEPAGE,
                     decode_latin1);
}

/* What was written must read as what was meant */
static void check_written(enum text_format format, int memory_size)
{
    static char written[4 * MAX_INPUT + 20000];
    struct memory_output output = { written, 0, sizeof(written) };
    struct text_output writer = memory_output(&output);
    struct memory_file file;
    int count = lyrics.count;

    open_reader(&file, 0);
    if (!retime_file(&lyrics, 0, &reader, format, &writer))
        return;
    if (lyrics.is_full)
        return;
    file = (struct memory_file){ .bytes = written, .size = output.size };
    text_reader_open(&reader, memory_input(&file), TEXT_UNMARKED,
                     decode_latin1);
    lyrics_clear(&lyrics, memory, memory_size);
    parse_text(&lyrics, &reader, format);
    check_lyrics(&lyrics);
    assert(lyrics.offset == 0 || count == 0 || format == FORMAT_PLAIN ||
           output.size > TEXT_LINE_MAX);
}

static void read_all_ways(void)
{
    static const struct tag_reading reading = { TEXT_UNMARKED, decode_latin1,
                                                26122 };
    int memory_size = below(3) ? (int)sizeof(memory)
                               : below(600) * 4;
    int largest_read = below(3) ? 0 : 1 + below(9);
    struct memory_file file;

    for (int format = FORMAT_LRC; format <= FORMAT_PLAIN; format++) {
        open_reader(&file, largest_read);
        lyrics_clear(&lyrics, memory, memory_size);
        parse_text(&lyrics, &reader, format);
        check_lyrics(&lyrics);
        if (format != FORMAT_PLAIN)
            check_written(format, memory_size);
    }
    for (int look = 0; look < TAG_LOOKS; look++) {
        file = (struct memory_file){ .bytes = input, .size = input_size,
                                     .largest_read = largest_read };
        struct tag_file tag = memory_tag_file(&file);
        lyrics_clear(&lyrics, memory, memory_size);
        tag_lyrics_read(&lyrics, &reader, &tag, look, &reading);
        check_lyrics(&lyrics);
    }
}

int main(int argc, char **argv)
{
    static struct line_builder builder_memory;
    int seconds = argc > 1 ? atoi(argv[1]) : 60;
    unsigned seed = argc > 2 ? strtoul(argv[2], NULL, 0) : 1;
    time_t end = time(NULL) + seconds;
    long rounds = 0;

    builder = &builder_memory;
    while (time(NULL) < end) {
        srand(seed + rounds);
        int chosen = below(sizeof(seeds) / sizeof(*seeds));
        input_size = seeds[chosen].size;
        memcpy(input, seeds[chosen].text, input_size);
        for (int i = below(30); i >= 0; i--)
            change_once();
        read_all_ways();
        rounds++;
    }
    printf("%ld inputs read, nothing found\n", rounds);
    return 0;
}
