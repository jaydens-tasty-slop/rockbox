/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Changes good files at random, opens them and looks around in them, for
 * some seconds. The compiler's checks (see the Makefile) stop it at the first
 * wrong access.
 *   wave_fuzz SECONDS [SEED] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "support.h"

#define MOST_BYTES 20000

static const uint32_t odd_numbers[] = {
    0, 1, 2, 3, 7, 8, 16, 24, 32, 0x7f, 0x80, 0xff, 0xfffe, 0xffff, 0x10000,
    0x7fffffff, 0x80000000, 0xfffffff0, 0xffffffff,
};
static const char *const names[] = { "fmt ", "data", "ds64", "LIST", "RF64" };

static int below(int limit)
{
    return rand() % limit;
}

/* ---- files ---- */

static void make_file(struct memory_file *file)
{
    static const int tags[] = { 1, 1, 1, 3, 0xfffe };
    int data = below(4) ? below(300) : below(MOST_BYTES - 100);

    file->size = 0;
    file->fails_after = below(10) ? -1 : below(30);
    put_header(file, tags[below(5)], 1 + below(3), 900 + below(200000),
               8 * (1 + below(4)), data);
    for (int i = 0; i < data; i++)
        file->bytes[file->size++] = rand() >> 5;
}

static void damage(struct memory_file *file)
{
    int at = below(below(5) ? 60 : file->size);
    uint32_t number = odd_numbers[below(19)];
    int size = 1 << below(3);

    if (at + 4 > (int)file->size)
        return;
    switch (below(4)) {
    case 0:
        file->bytes[at] = rand() >> 3;
        break;
    case 1:
        memcpy(file->bytes + at, &number, size);
        break;
    case 2:
        memcpy(file->bytes + at, names[below(5)], 4);
        break;
    default:
        file->size = at + 1;
    }
}

/* ---- looking around ---- */

static struct overview shown[2], whole;

static void look(struct view *view, const struct wave *wave)
{
    switch (below(4)) {
    case 0:
        view_zoom(view, wave, below(7) - 3, below(view->width));
        break;
    case 1:
        view_scroll_to(view, wave, (int64_t)view->first + below(400) - 200);
        break;
    case 2:
        view_move_marker(view, wave, below(400) - 200);
        break;
    default:
        view->marker = view_frame(view, wave, below(view->width));
        view_show_marker(view, wave);
    }
}

static void read_some(struct overview *overview, const struct wave *wave,
                      const struct wave_source *source)
{
    static uint8_t buffer[BLOCK_BYTES];
    struct changes changes;

    for (int i = below(60); i > 0; i--)
        overview_step(overview, wave, source, buffer, &changes);
}

static void look_around(const struct wave *wave, struct memory_file *file)
{
    struct wave_source source = memory_source(file);
    bool is_well = file->fails_after < 0;
    struct view view;

    view_reset(&view, wave, 1 + below(OVERVIEW_COLUMNS));
    whole = (struct overview){ .scale = view.scale, .count = view.width,
                               .lanes = 1, .most_blocks = 1 + below(4) };
    shown[0] = whole;
    for (int i = 0; i < 12; i++) {
        struct overview *before = &shown[i % 2], *next = &shown[!(i % 2)];
        look(&view, wave);
        next->first = view.first;
        next->scale = view.scale;
        next->count = view.width;
        next->lanes = 1 + below(2);
        next->most_blocks = below(3) ? UINT32_MAX : 1u + below(5);
        overview_carry_over(next, before, &whole);
        read_some(next, wave, &source);
        read_some(&whole, wave, &source);
        overview_known(next, wave);
    }
    read_everything(&shown[0], wave, &source);
    if (is_well && overview_is_exact(&shown[0], wave))
        check_columns(&shown[0], wave, file);
}

int main(int argc, char **argv)
{
    time_t end = time(NULL) + (argc > 1 ? atoi(argv[1]) : 10);
    long files = 0, good = 0;

    srand(argc > 2 ? atoi(argv[2]) : time(NULL));
    while (time(NULL) < end) {
        /* memory of the file's own size, so that nothing beyond is read */
        static uint8_t bytes[MOST_BYTES];
        struct memory_file file = { bytes, 0, -1 };
        struct wave wave;
        make_file(&file);
        for (int i = below(5); i > 0; i--)
            damage(&file);
        file.bytes = malloc(file.size);
        memcpy(file.bytes, bytes, file.size);
        struct wave_source source = memory_source(&file);
        files++;
        if (wave_open(&wave, &source) == WAVE_OK) {
            good++;
            look_around(&wave, &file);
        }
        free(file.bytes);
    }
    printf("%ld files, %ld of them opened\n", files, good);
    return 0;
}
