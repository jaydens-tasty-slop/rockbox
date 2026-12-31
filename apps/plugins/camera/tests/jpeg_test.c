/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The JPEG encoder on the PC. "jpeg_test write DIR" writes pictures and what they were made from (PPM)
 * for a comparison with another decoder. */
#include "card.h"
#include "jpeg_encoder.h"

static uint8_t file[1 << 20];           /* what an output has flushed */
static size_t file_size, file_limit;

static bool flush_to_file(struct jpeg_output *output)
{
    if (file_size + output->used > file_limit)
        return false;
    memcpy(file + file_size, output->buffer, output->used);
    file_size += output->used;
    output->used = 0;
    return true;
}

enum pattern { NOISE, SMOOTH, STRIPES, BLACK, WHITE, PATTERNS };

static fb_data pattern_pixel(enum pattern pattern, int x, int y, int width,
                             int height)
{
    switch (pattern) {
    case NOISE:
        return random_number(65536);
    case SMOOTH:
        return (x * 31 / width) << 11 | (y * 63 / height) << 5 |
               (31 - x * 31 / width);
    case STRIPES:
        return (x ^ y) & 1 ? 0xffff : 0;
    case WHITE:
        return 0xffff;
    default:
        return 0;
    }
}

/* Heap blocks of just the size, so that the sanitizer sees any byte read or
 * written outside them */
static fb_data *make_picture(enum pattern pattern, int width, int height,
                             int stride)
{
    fb_data *pixels = malloc(((height - 1) * stride + width) * sizeof(*pixels));

    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            pixels[y * stride + x] = pattern_pixel(pattern, x, y, width,
                                                   height);
    return pixels;
}

static bool encode(const fb_data *pixels, int width, int height, int stride,
                   int quality, size_t buffer_size)
{
    struct jpeg_output output = {
        .buffer = malloc(buffer_size), .size = buffer_size,
        .flush = flush_to_file,
    };
    struct jpeg_encoder encoder;

    file_size = 0;
    jpeg_begin(&encoder, &output,
               &(struct jpeg_picture){ width, height, quality });
    for (int y = 0; y < height; y += JPEG_STRIP)
        jpeg_add_rows(&encoder, pixels + y * stride, stride,
                      MIN(JPEG_STRIP, height - y));
    bool done = jpeg_end(&encoder);
    free(output.buffer);
    return done;
}

/* No marker within the picture's data, and one at the end */
static void check_file(void)
{
    size_t i = 2;

    CHECK(file[0] == 0xff && file[1] == 0xd8);
    while (file[i + 1] != 0xda) {
        CHECK(file[i] == 0xff);
        i += 2 + (file[i + 2] << 8 | file[i + 3]);
        CHECK(i < file_size);
    }
    for (i += 2 + 12; i < file_size - 2; i++)
        if (file[i] == 0xff)
            CHECK(file[++i] == 0);
    CHECK(file[file_size - 2] == 0xff && file[file_size - 1] == 0xd9);
}

static void test_sizes(void)
{
    for (int height = 1; height <= 50; height++)
        for (int width = 1; width <= 50; width++) {
            enum pattern pattern = random_number(PATTERNS);
            int stride = width + random_number(3);
            fb_data *pixels = make_picture(pattern, width, height, stride);

            CHECK(encode(pixels, width, height, stride,
                         1 + random_number(100), JPEG_LEAST_OUTPUT));
            check_file();
            free(pixels);
        }
}

static void test_qualities(void)
{
    for (int quality = 1; quality <= 100; quality++)
        for (int pattern = 0; pattern < PATTERNS; pattern++) {
            fb_data *pixels = make_picture(pattern, 64, 48, 64);

            CHECK(encode(pixels, 64, 48, 64, quality, 5000));
            check_file();
            free(pixels);
        }
}

static void test_full_card(void)
{
    fb_data *pixels = make_picture(NOISE, 64, 48, 64);

    CHECK(encode(pixels, 64, 48, 64, 90, JPEG_LEAST_OUTPUT));
    size_t whole = file_size;
    for (file_limit = 0; file_limit < whole; file_limit++)
        CHECK(!encode(pixels, 64, 48, 64, 90, JPEG_LEAST_OUTPUT));
    CHECK(encode(pixels, 64, 48, 64, 90, JPEG_LEAST_OUTPUT));
    file_limit = sizeof(file);
    free(pixels);
}

/* All in one buffer, of every size */
static void test_small_buffers(void)
{
    fb_data *pixels = make_picture(NOISE, 40, 40, 40);
    int fitted = 0;

    for (size_t size = 0; size < 12000; size += 7) {
        struct jpeg_output output = { .buffer = malloc(size), .size = size };
        struct jpeg_encoder encoder;

        jpeg_begin(&encoder, &output, &(struct jpeg_picture){ 40, 40, 80 });
        jpeg_add_rows(&encoder, pixels, 40, 40);
        fitted += jpeg_end(&encoder);
        CHECK(output.used <= size);
        free(output.buffer);
    }
    CHECK(fitted > 0);
    free(pixels);
}

/* ---- for another decoder ---- */

static void write_ppm(const char *path, const fb_data *pixels, int width,
                      int height)
{
    FILE *out = fopen(path, "wb");

    fprintf(out, "P6 %d %d 255\n", width, height);
    for (int i = 0; i < width * height; i++) {
        fputc((pixels[i] >> 11) * 255 / 31, out);
        fputc(((pixels[i] >> 5) & 0x3f) * 255 / 63, out);
        fputc((pixels[i] & 0x1f) * 255 / 31, out);
    }
    fclose(out);
}

static void write_pictures(const char *folder)
{
    static const struct { int width, height; } sizes[] = {
        { 1, 1 }, { 2, 3 }, { 7, 9 }, { 16, 16 }, { 17, 15 }, { 33, 1 },
        { 120, 160 }, { 240, 180 }, { 240, 320 }, { 320, 240 }, { 333, 251 },
    };
    char path[512];

    for (size_t i = 0; i < ARRAYLEN(sizes) * PATTERNS; i++) {
        int width = sizes[i / PATTERNS].width;
        int height = sizes[i / PATTERNS].height;
        fb_data *pixels = make_picture(i % PATTERNS, width, height, width);

        snprintf(path, sizeof(path), "%s/%02zu.ppm", folder, i);
        write_ppm(path, pixels, width, height);
        CHECK(encode(pixels, width, height, width, 95, 4096));
        snprintf(path, sizeof(path), "%s/%02zu.jpg", folder, i);
        FILE *out = fopen(path, "wb");
        fwrite(file, 1, file_size, out);
        fclose(out);
        free(pixels);
    }
}

int main(int count, char **arguments)
{
    file_limit = sizeof(file);
    if (count == 3) {
        write_pictures(arguments[2]);
        return 0;
    }
    test_sizes();
    test_qualities();
    test_full_card();
    test_small_buffers();
    puts("jpeg: all good");
    return 0;
}
