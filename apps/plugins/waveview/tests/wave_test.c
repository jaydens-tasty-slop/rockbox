/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "support.h"

#define ROOM (4 * 1024 * 1024)

static uint8_t bytes[ROOM];

static struct memory_file new_file(void)
{
    return (struct memory_file){ bytes, 0, -1 };
}

static enum wave_status open_file(struct wave *wave, struct memory_file *file)
{
    struct wave_source source = memory_source(file);

    return wave_open(wave, &source);
}

/* ---- headers ---- */

static void test_sizes(void)
{
    static const struct { uint32_t said, there, frames; } cases[] = {
        { 400, 400, 100 },
        { 0, 400, 100 },                /* never filled in */
        { 0xffffffff, 400, 100 },
        { 0x80000000, 400, 100 },
        { 200, 400, 50 },               /* something follows */
        { 400, 203, 50 },               /* cut off in a frame */
        { 400, 3, 0 },
    };
    struct wave wave;

    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        struct memory_file file = new_file();
        put_header(&file, 1, 2, 44100, 16, cases[i].said);
        file.size += cases[i].there;
        enum wave_status status = open_file(&wave, &file);
        assert(status == (cases[i].frames ? WAVE_OK : WAVE_IS_EMPTY));
        assert(wave.frames == cases[i].frames);
        assert(wave.data_start == 44);
    }
}

static void test_other_chunks(void)
{
    struct memory_file file = new_file();
    struct wave wave;

    put_text(&file, "RF64");
    put_number(&file, 0xffffffff, 4);
    put_text(&file, "WAVEds64");
    put_number(&file, 28, 4);
    put_number(&file, 1000, 8);
    put_number(&file, 60, 8);           /* of the samples */
    put_number(&file, 10, 8);
    put_number(&file, 0, 4);
    put_text(&file, "LIST");
    put_number(&file, 5, 4);            /* odd: a byte of padding follows */
    put_text(&file, "abcdef");
    put_text(&file, "fmt ");
    put_number(&file, 40, 4);
    put_number(&file, 0xfffe, 2);
    put_number(&file, 2, 2);
    put_number(&file, 96000, 4);
    put_number(&file, 0, 4);
    put_number(&file, 6, 2);
    put_number(&file, 24, 2);
    put_number(&file, 22, 2);
    put_number(&file, 24, 2);
    put_number(&file, 3, 4);
    put_number(&file, 1, 2);
    put_text(&file, "01234567890123");
    put_text(&file, "data");
    put_number(&file, 0xffffffff, 4);
    file.size += 90;
    assert(open_file(&wave, &file) == WAVE_OK);
    assert(wave.frames == 10 && wave.bits == 24 && wave.rate == 96000);
}

static void test_refused(void)
{
    static const struct { int tag, channels, rate, bits; } cases[] = {
        { 2, 2, 44100, 4 }, { 1, 0, 44100, 16 }, { 1, 2, 0, 16 },
        { 1, 2, 999, 16 },
        { 1, 2, 44100, 0 }, { 1, 2, 44100, 64 }, { 3, 2, 44100, 64 },
        { 1, 65535, 44100, 16 }, { 6, 1, 8000, 8 },
    };
    struct wave wave;

    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        struct memory_file file = new_file();
        put_header(&file, cases[i].tag, cases[i].channels, cases[i].rate,
                   cases[i].bits, 400);
        file.size += 400;
        assert(open_file(&wave, &file) == WAVE_IS_PACKED);
    }
    struct memory_file file = new_file();
    assert(open_file(&wave, &file) == WAVE_IS_OTHER);
    put_text(&file, "ID3\3 and so on, a song of another kind");
    assert(open_file(&wave, &file) == WAVE_IS_OTHER);
}

/* ---- samples ---- */

static void test_samples(void)
{
    static const struct { int tag, bits; uint32_t value; int sample; } cases[] = {
        { 1, 8, 128, 0 }, { 1, 8, 0, -32768 }, { 1, 8, 255, 32512 },
        { 1, 16, 0x8000, -32768 }, { 1, 16, 0x7fff, 32767 },
        { 1, 24, 0x800000, -32768 }, { 1, 24, 0x123456, 0x1234 },
        { 1, 32, 0x80000000, -32768 }, { 1, 32, 0x7fffffff, 32767 },
        { 3, 32, 0x00000000, 0 }, { 3, 32, 0x3f000000, 16384 },
        { 3, 32, 0xbf000000, -16384 }, { 3, 32, 0x3f800000, 32767 },
        { 3, 32, 0x3e800000, 8192 }, { 3, 32, 0x7f800000, 32767 },
        { 3, 32, 0xffc00000, -32767 }, { 3, 32, 0x38000000, 1 },
        { 3, 32, 0x00000001, 0 },
    };
    struct wave wave;

    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        struct memory_file file = new_file();
        int samples[2];
        put_header(&file, cases[i].tag, 1, 8000, cases[i].bits, 4);
        put_number(&file, cases[i].value, cases[i].bits / 8);
        assert(open_file(&wave, &file) == WAVE_OK);
        wave_read_frame(&wave, bytes + wave.data_start, 1, samples);
        assert(samples[0] == cases[i].sample);
    }
}

/* ---- columns ---- */

static struct memory_file noise_file(int channels, int bits, uint32_t frames)
{
    struct memory_file file = new_file();
    uint32_t size = frames * channels * (bits / 8);

    put_header(&file, 1, channels, 44100, bits, size);
    for (uint32_t i = 0; i < size; i++)
        file.bytes[file.size++] = rand() >> 7;
    return file;
}

static void check_stretch(struct memory_file *file, const struct wave *wave,
                          struct view *view, int lanes)
{
    static struct overview overview;
    struct wave_source source = memory_source(file);

    overview = (struct overview){ .first = view->first, .scale = view->scale,
                                  .count = view->width, .lanes = lanes,
                                  .most_blocks = UINT32_MAX };
    read_everything(&overview, wave, &source);
    assert(overview_is_exact(&overview, wave));
    check_columns(&overview, wave, file);
}

static void test_columns(void)
{
    static const uint32_t lengths[] = { 1, 7, 239, 240, 241, 5000, 300007 };
    static const int all_bits[] = { 8, 16, 24, 32 };
    struct wave wave;
    struct view view;

    for (int i = 0; i < 4 * 7; i++) {
        int channels = 1 + i % 3;
        struct memory_file file = noise_file(channels, all_bits[i % 4],
                                             lengths[i / 4]);
        assert(open_file(&wave, &file) == WAVE_OK);
        assert(wave.frames == lengths[i / 4]);
        view_reset(&view, &wave, 240);
        check_stretch(&file, &wave, &view, channels > 1 ? 2 : 1);
        while (view_can_zoom_in(&view)) {
            view_zoom(&view, &wave, 1, 200);
            check_stretch(&file, &wave, &view, 1);
        }
    }
}

/* A pan keeps what is known, and what comes in is read */
static void test_carry_over(void)
{
    static struct overview one, two;
    struct memory_file file = noise_file(2, 16, 300000);
    struct wave_source source = memory_source(&file);
    struct wave wave;

    assert(open_file(&wave, &file) == WAVE_OK);
    one = (struct overview){ .first = 100, .scale = 100, .count = 240,
                             .lanes = 2, .most_blocks = UINT32_MAX };
    read_everything(&one, &wave, &source);
    two = one;
    two.first = 150;
    overview_carry_over(&two, &one, NULL);
    for (int i = 0; i < 240; i++)
        assert(!two.columns[i].frames == (i >= 190));
    assert(overview_percent(&two, &wave) == 79);
    read_everything(&two, &wave, &source);
    check_columns(&two, &wave, &file);
}

/* ---- the view ---- */

static void test_view(void)
{
    struct wave wave = { .frames = 4000000000u, .rate = 44100 };
    struct view view;

    view_reset(&view, &wave, 240);
    assert(overview_total(&wave, view.scale) <= 240);
    while (view_can_zoom_in(&view)) {
        uint32_t before = view_frame(&view, &wave, 120);
        view_zoom(&view, &wave, 1, 120);
        assert((uint32_t)abs((int)(view_frame(&view, &wave, 120) - before)) <=
               view.scale);
    }
    view_move_marker(&view, &wave, 1000);
    assert(view.marker == 1000 && view_x(&view, view.marker) < 240);
    view_scroll_to(&view, &wave, INT64_MAX / 2);
    assert(view_frame(&view, &wave, 239) == wave.frames - 1);
    view_zoom(&view, &wave, -100, 0);
    assert(view.zoom == 0 && view.first == 0);
    assert(wave_milliseconds(&wave, wave_frame_at(&wave, 5000)) == 5000);
}

int main(void)
{
    test_sizes();
    test_other_chunks();
    test_refused();
    test_samples();
    test_columns();
    test_carry_over();
    test_view();
    puts("wave viewer: all passed");
    return 0;
}
