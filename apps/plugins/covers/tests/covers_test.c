/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card.h"
#include "../card_sort.h"
#include "../mark_label.h"
#include "../picture_file.h"
#include "../shelf_layout.h"
#include <assert.h>
#include <stdio.h>

#define ALBUMS 12

/* ---- pictures ---- */

/* Every album's picture is another one, soft and with an edge */
static rgb565 pixel_of(int album, int x, int y)
{
    bool in_box = x > 20 + album && x < 70 && y > 30 && y < 50 + 2 * album;

    return in_box ? rgb565_pack(250, 20 * album, 30)
                  : rgb565_pack(2 * x, 2 * y, 20 * album);
}

static struct album_key key_of(int album)
{
    /* some share their place in the table */
    return (struct album_key){ 1000 + album % 5, 77 * album };
}

static void draw_picture(int album, bool upwards)
{
    rgb565 row[LARGE_SIDE];

    for (int i = 0; i < LARGE_SIDE; i++) {
        int y = upwards ? LARGE_SIDE - 1 - i : i;

        for (int x = 0; x < LARGE_SIDE; x++)
            row[x] = pixel_of(album, x, y);
        picture_file_row(y, row);
    }
}

static bool make_picture(int album)
{
    if (!picture_file_begin())
        return false;
    draw_picture(album, album % 2);
    return picture_file_finish(key_of(album), 100 + album);
}

static int difference(rgb565 a, rgb565 b)
{
    return abs((a >> 11) - (b >> 11)) * 8 +
           abs((a >> 5 & 0x3f) - (b >> 5 & 0x3f)) * 4 +
           abs((a & 0x1f) - (b & 0x1f)) * 8;
}

static void check_large(int album)
{
    static struct block blocks[LARGE_BYTES / sizeof(struct block)];
    struct block_reader reader;
    rgb565 row[LARGE_SIDE];
    long sum = 0;

    assert(picture_file_read(key_of(album), LARGE_SIDE, blocks));
    block_reader_begin(&reader, blocks, LARGE_SIDE, 0, 0);
    for (int y = 0; y < LARGE_SIDE; y++) {
        block_reader_row(&reader, y, row);
        for (int x = 0; x < LARGE_SIDE; x++)
            sum += difference(row[x], pixel_of(album, x, y));
    }
    assert(sum / (LARGE_SIDE * LARGE_SIDE) < 12);
}

static void check_small(int album)
{
    static struct block blocks[SMALL_BYTES / sizeof(struct block)];
    struct block_reader reader;
    rgb565 row[SMALL_SIDE];

    assert(picture_file_read(key_of(album), SMALL_SIDE, blocks));
    block_reader_begin(&reader, blocks, SMALL_SIDE, 0, 0);
    block_reader_row(&reader, 2, row);
    assert(difference(row[60], pixel_of(album, 120, 4)) < 60);
}

/* How many are there; those must be right */
static int check_pictures(void)
{
    int made = 0;

    for (int album = 0; album < ALBUMS; album++) {
        uint32_t stamp = 0;

        if (picture_file_state(key_of(album), &stamp) != PICTURE_MADE)
            continue;
        assert(stamp == 100u + album);
        check_large(album);
        check_small(album);
        made++;
    }
    return made;
}

static void test_picture_file(void)
{
    card_clear();
    assert(picture_file_open(ALBUMS));
    for (int album = 0; album < ALBUMS; album++)
        assert(make_picture(album));
    assert(picture_file_mark_missing((struct album_key){ 5, 5 }, 9));
    assert(check_pictures() == ALBUMS);
    picture_file_close();
    assert(card_open_files() == 0);

    assert(picture_file_open(ALBUMS));
    assert(check_pictures() == ALBUMS);
    assert(picture_file_state((struct album_key){ 5, 5 }, NULL) ==
           PICTURE_MISSING);
    /* one given up half way leaves the others alone */
    assert(picture_file_begin());
    assert(make_picture(3));
    assert(check_pictures() == ALBUMS);
    picture_file_close();
}

/* The power goes at every write in turn */
static void test_power_cuts(void)
{
    int cut = 0, most = 0;
    bool finished = false;

    for (; !finished; cut++) {
        card_clear();
        card_cut_power_after(cut + 1);
        picture_file_open(ALBUMS);
        for (int album = 0; album < 4; album++)
            make_picture(album);
        picture_file_close();
        finished = !card_lost_power();
        card_restart();

        assert(picture_file_open(ALBUMS));
        int made = check_pictures();
        assert(made >= most);
        most = made;
        for (int album = 0; album < ALBUMS; album++)
            if (picture_file_state(key_of(album), NULL) == PICTURE_UNKNOWN)
                assert(make_picture(album));
        assert(check_pictures() == ALBUMS);
        picture_file_close();
    }
    assert(most == 4);
    printf("%d power cuts\n", cut);
}

static void test_full_card(void)
{
    card_clear();
    assert(picture_file_open(ALBUMS));
    assert(make_picture(1));
    card_set_free(1000);
    assert(!make_picture(2) && picture_file_is_full());
    assert(check_pictures() == 1);
    picture_file_close();
    card_clear();
    assert(!picture_file_open(ALBUMS));
    assert(picture_file_state(key_of(1), NULL) == PICTURE_UNKNOWN);
    picture_file_close();
    card_set_free(1000000);
}

static void test_many_entries(void)
{
    card_clear();
    assert(picture_file_open(1500));
    for (uint32_t i = 0; i < 1500; i++)
        assert(picture_file_mark_missing((struct album_key){ i * 7919, i },
                                         i));
    for (uint32_t i = 0; i < 1500; i++) {
        uint32_t stamp;
        assert(picture_file_state((struct album_key){ i * 7919, i }, &stamp)
               == PICTURE_MISSING && stamp == i);
    }
    picture_file_close();
}

/* ---- sorting ---- */

static void test_sort(int count, size_t memory_size)
{
    static struct card_sort sort;
    static char memory[20000] __attribute__((aligned(8)));
    struct sort_record record = { .key = { 0 } }, last = { .key = { 0 } };
    int64_t sum = 0;
    int found = 0;

    sort_begin(&sort, memory, memory_size, "/sort");
    for (int i = 0; i < count; i++) {
        record.key[0] = rand() % 50;
        record.key[1] = rand() % 50;
        record.key[2] = i;
        record.data[0] = i * 3;
        sum += i;
        sort_add(&sort, &record);
    }
    while (sort_next(&sort, &record)) {
        assert(record.data[0] == record.key[2] * 3);
        assert(found == 0 || last.key[0] < record.key[0] ||
               (last.key[0] == record.key[0] &&
                (last.key[1] < record.key[1] ||
                 (last.key[1] == record.key[1] &&
                  last.key[2] < record.key[2]))));
        last = record;
        sum -= record.key[2];
        found++;
    }
    assert(!sort.failed && found == count && sum == 0);
    sort_end(&sort);
    assert(card_open_files() == 0);
}

/* ---- letters ---- */

static void test_letters(void)
{
    char text[12];

    assert(mark_letter("amber") == 'A' && mark_letter("Amber") == 'A');
    assert(mark_letter("99 songs") == '#' && mark_letter("(untitled)") == '#');
    assert(mark_letter("\u00e9t\u00e9") == 0xc9);
    assert(mark_letter("\u0432\u0435\u0447\u0435\u0440") == 0x412);
    assert(mark_letter("\u9759\u304b") == mark_letter("\u591c"));
    assert(mark_letter("") == '#');
    name_initials("the long grade", text, sizeof(text));
    assert(strcmp(text, "TL") == 0);
    name_initials("Salt & Signal", text, sizeof(text));
    assert(strcmp(text, "SS") == 0);
    name_initials("", text, sizeof(text));
    assert(text[0] == '\0');
}

/* ---- the shelf's screen ---- */

/* Every height between header and buttons, with every font and picture: what
 * is there stands one under the other and ends above the buttons */
static void test_shelf_layout(void)
{
    static const int sides[] = { 80, 96, 112, 128 };

    for (int s = 0; s < 4; s++)
        for (int height = 40; height <= 320; height++)
            for (int text = 8; text <= 40; text++)
                for (int bar = 8; bar <= 60; bar++) {
                    struct rect area = { 10, 50, 220, height };
                    struct shelf_layout l = shelf_lay_out(area, sides[s], text,
                                                          bar);

                    assert(l.stage.y >= 50 && l.stage.h == l.side);
                    assert(l.side <= sides[s]);
                    assert(l.texts.y >= rect_bottom(l.stage));
                    assert(l.texts.h == l.lines * text);
                    assert(l.bar.y >= rect_bottom(l.texts));
                    assert(l.bar.h == bar || l.bar.h == 0);
                    assert(rect_bottom(l.bar) <= 50 + height);
                    if (height >= sides[s] + 2 * text + bar)
                        assert(l.side == sides[s] && l.lines == 2 &&
                               l.bar.h == bar);
                }
}

int main(void)
{
    test_shelf_layout();
    test_picture_file();
    test_power_cuts();
    test_full_card();
    test_many_entries();
    card_clear();
    test_sort(0, 20000);
    test_sort(500, 20000);
    test_sort(30000, 20000);
    test_letters();
    puts("covers: all good");
    return 0;
}
