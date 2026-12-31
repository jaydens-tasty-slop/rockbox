/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The AVI writer and its repair on the PC: "avi_test FOLDER". FOLDER is for the
 * files. It is best in memory (/dev/shm): there are a hundred thousand of them,
 * one after the other. */
#include "card.h"
#include "avi_format.h"
#include "avi_repair.h"

static char path[512];
static uint8_t *block;
static struct avi_index *part_memory;
static struct avi_memory memory;

static void set_block_size(size_t size)
{
    free(block);
    block = malloc(size);
    memory = (struct avi_memory){ block, size, part_memory };
}

/* ---- a reader of our own, which believes nothing ---- */

struct contents { uint32_t pictures, samples, lines, dropped; bool indexed; };

static uint8_t *read_whole_file(uint32_t *size)
{
    int file = open(path, O_RDONLY);
    CHECK(file >= 0);
    *size = lseek(file, 0, SEEK_END);
    uint8_t *bytes = malloc(*size + 1);
    CHECK(pread(file, bytes, *size, 0) == (ssize_t)*size);
    close(file);
    return bytes;
}

static void check_index(const uint8_t *bytes, uint32_t at, uint32_t size,
                        struct contents *contents)
{
    uint32_t expected = AVI_HEADER_SIZE;

    CHECK(avi_read_word(bytes + at) == AVI_ID("idx1"));
    CHECK(avi_read_word(bytes + at + 4) == size - at - 8);
    for (at += 8; at < size; at += AVI_INDEX_LINE, contents->lines++) {
        uint32_t chunk = avi_read_word(bytes + at + 8) + AVI_HEADER_SIZE - 4;

        while (avi_read_word(bytes + expected) == AVI_OTHER)
            expected += avi_chunk_bytes(avi_read_word(bytes + expected + 4));
        CHECK(chunk == expected);
        CHECK(!memcmp(bytes + chunk, bytes + at, 4));
        CHECK(!memcmp(bytes + chunk + 4, bytes + at + 12, 4));
        expected += avi_chunk_bytes(avi_read_word(bytes + chunk + 4));
    }
    contents->indexed = true;
}

/* A finished file: every size in it is right */
static bool contents_are_known = true;

static struct contents check_file(void)
{
    struct contents contents = { 0 };
    uint32_t size, chunks = 0;
    uint8_t *bytes = read_whole_file(&size);
    uint32_t movie_end = AVI_HEADER_SIZE - 4 + avi_read_word(bytes + 504);
    uint32_t at = AVI_HEADER_SIZE;

    CHECK(avi_read_word(bytes + 4) == size - 8);
    CHECK(movie_end <= size);
    while (at < movie_end) {
        uint32_t id = avi_read_word(bytes + at);
        uint32_t length = avi_read_word(bytes + at + 4);

        if (id == AVI_PICTURE) {
            for (uint32_t i = 0; i < length && contents_are_known; i++)
                CHECK(bytes[at + 8 + i] == (uint8_t)(i * 7 + length));
            contents.pictures++;
            contents.dropped += length == 0;
        } else if (id == AVI_SOUND)
            contents.samples += length / 2;
        else
            CHECK(id == AVI_OTHER);
        chunks += id != AVI_OTHER;
        at += avi_chunk_bytes(length);
    }
    CHECK(at == movie_end);
    if (movie_end < size) {
        check_index(bytes, movie_end, size, &contents);
        CHECK(contents.lines == chunks);
    }
    CHECK(avi_read_word(bytes + 48) == contents.pictures);
    CHECK(avi_read_word(bytes + 140) == contents.pictures);
    if (avi_read_word(bytes + 212) == AVI_ID("LIST"))
        CHECK(avi_read_word(bytes + 212 + 52) == contents.samples);
    free(bytes);
    return contents;
}

/* ---- videos ---- */

static struct avi_writer writer;

/* A picture in pieces, as an encoder makes them. The bytes say where they
 * belong, so that the reader sees any that is wrong. */
static bool write_picture(uint32_t size, bool keep)
{
    static uint8_t piece[17000];
    bool going = avi_begin_picture(&writer);

    for (uint32_t done = 0; done < size && going;) {
        uint32_t count = 1 + random_number(sizeof(piece));

        count = MIN(count, size - done);
        for (uint32_t i = 0; i < count; i++)
            piece[i] = (done + i) * 7 + size;
        going = avi_add_bytes(&writer, piece, count);
        done += count;
    }
    return going && avi_end_picture(&writer, keep);
}

/* false: no more could be written */
static bool write_video(int pictures, int most_bytes, bool sound)
{
    static int16_t samples[2000];
    const struct avi_format format = { 240, 180, 15, sound ? 22050 : 0 };
    bool going = avi_begin(&writer, path, &format, &memory);

    for (int i = 0; i < pictures && going; i++) {
        uint32_t size = 1 + random_number(most_bytes);

        if (sound)
            going = avi_add_sound(&writer, samples, random_number(2000));
        if (going && random_number(6) == 0)     /* one that breaks off */
            going = write_picture(1 + random_number(most_bytes), false);
        if (going && i && random_number(5) == 0)
            going = avi_add_missing_picture(&writer);
        else if (going)
            going = write_picture(size, true);
        if (random_number(20) == 0)
            block_file_checkpoint(&writer.file);
    }
    return going;
}

static void test_whole_videos(void)
{
    static const int lengths[] = { 1, 2, 100, 511, 512, 513, 1023, 1024,
                                   1025, 5000 };

    for (size_t i = 0; i < ARRAYLEN(lengths) * 2; i++) {
        CHECK(write_video(lengths[i / 2], i % 3 ? 3000 : 60000, i % 2));
        CHECK(avi_size(&writer) >= writer.file.written);
        CHECK(avi_finish(&writer) == AVI_DONE);
        struct contents contents = check_file();
        CHECK(contents.indexed);
        CHECK(contents.pictures == (uint32_t)lengths[i / 2]);
        CHECK(contents.samples == writer.samples);
    }
    CHECK(write_video(0, 1, true));
    CHECK(avi_finish(&writer) == AVI_EMPTY);
}

/* A card that is full after every possible number of bytes */
static void test_full_card(void)
{
    uint32_t seed = random_state, whole, results[AVI_FAILED + 1] = { 0 };

    CHECK(write_video(12, 700, true));
    CHECK(avi_finish(&writer) == AVI_DONE);
    whole = writer.file.written;
    for (card_size = 0; card_size < (off_t)whole; card_size++) {
        random_state = seed;
        unlink(path);
        write_video(12, 700, true);
        enum avi_result result = avi_finish(&writer);
        results[result]++;
        CHECK(result != AVI_DONE || check_file().indexed);
        if (result == AVI_DONE || result == AVI_NOT_INDEXED)
            CHECK(check_file().pictures > 0);
        else
            CHECK(card_size < 512 + 8 + 4000 + 2 * (8 + 700 + 1));
    }
    card_size = (off_t)1 << 40;
    printf("full card, %u places: %u indexed, %u not, %u empty, %u failed\n",
           whole, results[0], results[1], results[2], results[3]);
}

/* The player stopped, and the file ends anywhere */
static void test_cut_files(void)
{
    uint32_t size, repaired = 0;
    uint8_t *bytes;

    CHECK(write_video(12, 700, true));
    block_file_close(&writer.file);
    bytes = read_whole_file(&size);
    for (uint32_t cut = 0; cut <= size; cut++) {
        struct avi_format format;
        uint32_t pictures = 1;
        int file = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);

        CHECK(write(file, bytes, cut) == (ssize_t)cut);
        close(file);
        CHECK(avi_read_info(path, &format, &pictures) == (cut >= 512));
        enum avi_result result = avi_repair_all(path, &memory);
        CHECK(result == AVI_DONE || result == AVI_EMPTY || cut < 512);
        if (result != AVI_DONE)
            continue;
        CHECK(check_file().indexed);
        CHECK(avi_read_info(path, &format, &pictures) && pictures);
        repaired++;
    }
    printf("cut files: %u of %u repaired\n", repaired, size);
    free(bytes);
}

/* What a card can have in a file after a crash: anything. Nothing may hang,
 * or be read or written outside its memory. */
static void test_damaged_files(void)
{
    uint32_t size;
    uint8_t *bytes;

    CHECK(write_video(12, 700, true));
    block_file_close(&writer.file);
    bytes = read_whole_file(&size);
    contents_are_known = false;
    for (int i = 0; i < 20000; i++) {
        uint32_t place = 512 + random_number(size - 512);
        uint32_t length = 1 + random_number(600);

        length = MIN(length, size - place);
        int file = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);

        CHECK(write(file, bytes, size) == (ssize_t)size);
        for (uint32_t j = 0; j < length; j++) {
            uint8_t byte = random_number(256);
            CHECK(pwrite(file, &byte, 1, place + j) == 1);
        }
        close(file);
        if (avi_repair_all(path, &memory) == AVI_DONE)
            check_file();
    }
    contents_are_known = true;
    free(bytes);
}

/* Up to the largest file */
static void test_largest_file(void)
{
    static int16_t samples[2000];
    const struct avi_format format = { 320, 240, 30, 44100 };
    int parts;

    CHECK(avi_begin(&writer, path, &format, &memory));
    while (write_picture(60001, random_number(20)) &&
           avi_add_sound(&writer, samples, ARRAYLEN(samples)))
        ;
    parts = writer.part_count;
    CHECK(avi_finish(&writer) == AVI_DONE);
    CHECK(check_file().indexed);
    CHECK(writer.file.written <= AVI_MOST_BYTES + AVI_MOST_PICTURE);
    printf("largest file: %u bytes, %d parts of the index\n", writer.file.written,
           parts);
    CHECK(avi_begin(&writer, path, &format, &memory));
    while (avi_add_missing_picture(&writer))
        ;
    CHECK(avi_finish(&writer) == AVI_DONE);
    CHECK(check_file().pictures >= AVI_MOST_PARTS * AVI_PART_ENTRIES);
}

int main(int count, char **arguments)
{
    CHECK(count == 2);
    snprintf(path, sizeof(path), "%s/camera_avi_test.avi", arguments[1]);
    part_memory = malloc(sizeof(*part_memory));
    set_block_size(32768);
    test_whole_videos();
    test_largest_file();
    set_block_size(1024);
    test_whole_videos();
    test_full_card();
    test_cut_files();
    test_damaged_files();
    set_block_size(4096);
    test_full_card();
    unlink(path);
    puts("avi: all good");
    return 0;
}
