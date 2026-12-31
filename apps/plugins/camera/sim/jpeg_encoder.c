/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "jpeg_encoder.h"
#include "jpeg_tables.h"
#include "lib/ui/ui_numbers.h"

/* An MCU is 16x16 pixels: four blocks of brightness and one of each of the
 * two colour differences, which have half the pixels each way */
#define MCU_SIZE   16
#define BLOCK_SIZE 8

/* The most bytes an MCU can take: a code of 16 bits and a value of 10 for
 * each coefficient, and each byte 0xFF is followed by a 0. With so much room
 * left, nothing has to be checked while it is written. */
#define MCU_MOST_BYTES 2560
_Static_assert(6 * 64 * (16 + 10) * 2 / 8 + 8 <= MCU_MOST_BYTES, "MCU");

struct mcu {
    int32_t luma[4][64];
    int32_t blue[64], red[64];          /* the colour differences */
};

/* ---- from pixels to samples ---- */

/* The camera's pixels are in the LCD's own order */
static inline unsigned pixel_value(fb_data pixel)
{
#if LCD_PIXELFORMAT == RGB565SWAPPED
    return __builtin_bswap16(pixel);
#else
    return pixel;
#endif
}

/* The colours of a pixel apart, with room to add up four of them: blue at
 * bit 0, red at 11, green at 21 */
static inline uint32_t spread(unsigned pixel)
{
    return (pixel & 0xf81f) | (pixel & 0x07e0) << 16;
}

static inline int luma_of(unsigned pixel)
{
    return jpeg_luma_high[pixel >> 8] + jpeg_luma_low[pixel & 0xff];
}

/* The two colour differences of the sum of four pixels, times
 * JPEG_SAMPLE_SCALE. The factors are the standard's times 2^14 and 255/31 or
 * 255/63; each row adds up to 0 for grey. */
static inline void put_chroma(int32_t *blue_out, int32_t *red_out,
                              uint32_t sum)
{
    int blue = sum & 0x7f, red = (sum >> 11) & 0x7f, green = sum >> 21;

    *blue_out = (67385 * blue - 22741 * red - 21968 * green) >> 14;
    *red_out = (67385 * red - 10958 * blue - 27766 * green) >> 14;
}

/* 8x8 pixels: a block of brightness, and a quarter of the two others */
static void convert_block(const fb_data *pixels, int stride, int32_t *luma,
                          int32_t *blue, int32_t *red)
{
    for (int y = 0; y < BLOCK_SIZE; y += 2) {
        const fb_data *upper = pixels, *lower = pixels + stride;

        for (int x = 0; x < BLOCK_SIZE; x += 2) {
            unsigned a = pixel_value(*upper++), b = pixel_value(*upper++);
            unsigned c = pixel_value(*lower++), d = pixel_value(*lower++);

            luma[0] = luma_of(a);
            luma[1] = luma_of(b);
            luma[BLOCK_SIZE] = luma_of(c);
            luma[BLOCK_SIZE + 1] = luma_of(d);
            luma += 2;
            put_chroma(blue++, red++,
                       spread(a) + spread(b) + spread(c) + spread(d));
        }
        pixels += 2 * stride;
        luma += BLOCK_SIZE;
        blue += BLOCK_SIZE / 2;
        red += BLOCK_SIZE / 2;
    }
}

static void convert_mcu(struct mcu *mcu, const fb_data *pixels, int stride)
{
    for (int i = 0; i < 4; i++) {
        int right = i % 2, down = i / 2;
        int quarter = down * 4 * BLOCK_SIZE + right * 4;

        convert_block(pixels + down * BLOCK_SIZE * stride + right * BLOCK_SIZE,
                      stride, mcu->luma[i], mcu->blue + quarter,
                      mcu->red + quarter);
    }
}

/* ---- the DCT ---- */

/* The method of Arai, Agui and Nakajima: five multiplications for eight
 * samples. What comes out is scaled by the factors below, which go into the
 * quantizer. */
#define FACTOR_BITS 12
#define TIMES(value, factor) \
    (((value) * (int)((factor) * (1 << FACTOR_BITS) + 0.5)) >> FACTOR_BITS)

static inline __attribute__((always_inline))
void transform_eight(int32_t *data, int step)
{
    int32_t sum07 = data[0] + data[7 * step];
    int32_t difference07 = data[0] - data[7 * step];
    int32_t sum16 = data[step] + data[6 * step];
    int32_t difference16 = data[step] - data[6 * step];
    int32_t sum25 = data[2 * step] + data[5 * step];
    int32_t difference25 = data[2 * step] - data[5 * step];
    int32_t sum34 = data[3 * step] + data[4 * step];
    int32_t difference34 = data[3 * step] - data[4 * step];

    /* the even half */
    int32_t outer = sum07 + sum34, outer_odd = sum07 - sum34;
    int32_t inner = sum16 + sum25, inner_odd = sum16 - sum25;
    int32_t turned = TIMES(inner_odd + outer_odd, 0.707106781);

    data[0] = outer + inner;
    data[4 * step] = outer - inner;
    data[2 * step] = outer_odd + turned;
    data[6 * step] = outer_odd - turned;

    /* the odd half */
    int32_t low = difference34 + difference25;
    int32_t middle = difference25 + difference16;
    int32_t high = difference16 + difference07;
    int32_t shared = TIMES(low - high, 0.382683433);
    int32_t low_part = TIMES(low, 0.541196100) + shared;
    int32_t high_part = TIMES(high, 1.306562965) + shared;
    int32_t middle_part = TIMES(middle, 0.707106781);
    int32_t plus = difference07 + middle_part;
    int32_t minus = difference07 - middle_part;

    data[5 * step] = minus + low_part;
    data[3 * step] = minus - low_part;
    data[step] = plus + high_part;
    data[7 * step] = plus - high_part;
}

static void transform(int32_t *block)
{
    for (int row = 0; row < BLOCK_SIZE; row++)
        transform_eight(block + row * BLOCK_SIZE, 1);
    for (int column = 0; column < BLOCK_SIZE; column++)
        transform_eight(block + column, BLOCK_SIZE);
}

/* cos(k * pi / 16) * sqrt(2) * 2^14, and 1 for k = 0 */
static const uint16_t dct_scale[8] = {
    16384, 22725, 21407, 19266, 16384, 12873, 8867, 4520
};

static void set_quantizer(struct jpeg_quantizer *quantizer, int kind,
                          int quality)
{
    int percent = quality < 50 ? 5000 / quality : 200 - 2 * quality;

    for (int i = 0; i < 64; i++) {
        int place = jpeg_zigzag[i];
        int step = (jpeg_steps[kind][place] * percent + 50) / 100;

        step = ui_clamp(step, 1, 255);
        quantizer->steps[i] = step;
        /* 2^32 / (step * 8 * JPEG_SAMPLE_SCALE * both scales) */
        quantizer->factors[i] =
            (1ull << 55) / ((uint64_t)step * dct_scale[place / 8] *
                            dct_scale[place % 8]);
    }
    quantizer->dc_codes = jpeg_dc_codes[kind];
    quantizer->ac_codes = jpeg_ac_codes[kind];
}

/* ---- bytes and bits ---- */

static void put_bytes(struct jpeg_output *output, const void *bytes,
                      size_t count)
{
    memcpy(output->buffer + output->used, bytes, count);
    output->used += count;
}

/* Is there room for `bytes` more? A full buffer is written out first. After
 * a failure the output starts again at its beginning, and is worth nothing. */
static void make_room(struct jpeg_output *output, size_t bytes)
{
    if (output->size - output->used >= bytes)
        return;
    if (output->failed || !output->flush || !output->flush(output))
        output->failed = true;
    output->used = 0;
}

/* The state while a block is written, kept in registers */
struct bit_writer { uint8_t *out; uint32_t bits; int free_bits; };

/* A byte 0xFF in the picture's data is followed by 0, to tell it from a
 * marker */
static inline uint8_t *put_word(uint8_t *out, uint32_t word)
{
    /* does any byte's top bit stay set when 1 is added below it? */
    if (!(word & ~(word + 0x01010101) & 0x80808080)) {
        uint32_t big_endian = __builtin_bswap32(word);
        memcpy(out, &big_endian, sizeof(big_endian));
        return out + sizeof(big_endian);
    }
    for (int shift = 24; shift >= 0; shift -= 8) {
        uint8_t byte = word >> shift;
        *out++ = byte;
        if (byte == 0xff)
            *out++ = 0;
    }
    return out;
}

/* `value` has no bits above `count`, which is 1..26 */
static inline void put_bits(struct bit_writer *writer, uint32_t value,
                            int count)
{
    int left = writer->free_bits - count;

    if (left > 0) {
        writer->bits |= value << left;
        writer->free_bits = left;
        return;
    }
    writer->out = put_word(writer->out, writer->bits | value >> -left);
    writer->free_bits = left + 32;
    writer->bits = left ? value << writer->free_bits : 0;
}

/* The value after its code: a negative one has its bits turned round */
static inline void put_value(struct bit_writer *writer, uint32_t code,
                             int value, int size)
{
    uint32_t bits = (value + (value >> 31)) & ((1u << size) - 1);

    put_bits(writer, (code & 0xffff) << size | bits, (code >> 24) + size);
}

static inline int bit_size(int value)
{
    unsigned magnitude = value < 0 ? -value : value;

    return magnitude ? 32 - __builtin_clz(magnitude) : 0;
}

/* ---- blocks ---- */

/* Divide by the quantizer's step, to the nearest */
static inline int quantize(int32_t coefficient, int32_t factor)
{
    return ((int64_t)coefficient * factor + 0x80000000ll) >> 32;
}

#define SYMBOL_END          0x00
#define SYMBOL_16_ZEROS     0xf0
#define LARGEST_VALUE       1023        /* of 10 bits, all but the first */

static void encode_block(struct jpeg_encoder *encoder, int32_t *block,
                         const struct jpeg_quantizer *quantizer, int *last_dc)
{
    struct bit_writer writer = {
        encoder->output->buffer + encoder->output->used, encoder->bits,
        encoder->free_bits
    };
    int zeros = 0;

    transform(block);
    int dc = quantize(block[0], quantizer->factors[0]);
    int change = dc - *last_dc, size = bit_size(change);
    *last_dc = dc;
    put_value(&writer, quantizer->dc_codes[size], change, size);

    for (int i = 1; i < 64; i++) {
        int value = quantize(block[jpeg_zigzag[i]], quantizer->factors[i]);

        if (value == 0) {
            zeros++;
            continue;
        }
        value = ui_clamp(value, -LARGEST_VALUE, LARGEST_VALUE);
        for (; zeros >= 16; zeros -= 16)
            put_value(&writer, quantizer->ac_codes[SYMBOL_16_ZEROS], 0, 0);
        size = bit_size(value);
        put_value(&writer, quantizer->ac_codes[zeros << 4 | size], value,
                  size);
        zeros = 0;
    }
    if (zeros)
        put_value(&writer, quantizer->ac_codes[SYMBOL_END], 0, 0);

    encoder->output->used = writer.out - encoder->output->buffer;
    encoder->bits = writer.bits;
    encoder->free_bits = writer.free_bits;
}

static void encode_mcu(struct jpeg_encoder *encoder, const fb_data *pixels,
                       int stride)
{
    struct mcu mcu;

    make_room(encoder->output, MCU_MOST_BYTES);
    convert_mcu(&mcu, pixels, stride);
    for (int i = 0; i < 4; i++)
        encode_block(encoder, mcu.luma[i], &encoder->luma,
                     &encoder->last_dc[0]);
    encode_block(encoder, mcu.blue, &encoder->chroma, &encoder->last_dc[1]);
    encode_block(encoder, mcu.red, &encoder->chroma, &encoder->last_dc[2]);
}

/* At the right and the bottom edge the last pixels are repeated */
static void encode_edge_mcu(struct jpeg_encoder *encoder,
                            const fb_data *pixels, int stride, int columns,
                            int rows)
{
    fb_data whole[MCU_SIZE * MCU_SIZE];

    for (int i = 0; i < MCU_SIZE * MCU_SIZE; i++) {
        int x = MIN(i % MCU_SIZE, columns - 1);
        int y = MIN(i / MCU_SIZE, rows - 1);
        whole[i] = pixels[y * stride + x];
    }
    encode_mcu(encoder, whole, MCU_SIZE);
}

static void encode_strip(struct jpeg_encoder *encoder, const fb_data *pixels,
                         int stride, int rows)
{
    for (int x = 0; x < encoder->width; x += MCU_SIZE) {
        int columns = encoder->width - x;

        if (columns >= MCU_SIZE && rows >= MCU_SIZE)
            encode_mcu(encoder, pixels + x, stride);
        else
            encode_edge_mcu(encoder, pixels + x, stride, columns, rows);
    }
}

void jpeg_add_rows(struct jpeg_encoder *encoder, const fb_data *pixels,
                   int stride, int rows)
{
    rows = MIN(rows, encoder->height - encoder->rows_done);
    encoder->rows_done += rows;
    for (; rows > 0 && !encoder->output->failed; rows -= MCU_SIZE) {
        encode_strip(encoder, pixels, stride, rows);
        pixels += MCU_SIZE * stride;
    }
}

/* ---- the file around the picture ---- */

static void put_segment(struct jpeg_output *output, uint8_t marker,
                        size_t length)
{
    const uint8_t bytes[] = {
        0xff, marker, (length + 2) >> 8, (length + 2) & 0xff
    };
    put_bytes(output, bytes, sizeof(bytes));
}

static void put_jfif(struct jpeg_output *output)
{
    /* version 1.1, square pixels, no thumbnail */
    static const uint8_t jfif[] = {
        'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0
    };
    put_segment(output, 0xe0, sizeof(jfif));
    put_bytes(output, jfif, sizeof(jfif));
}

static void put_quantizer(struct jpeg_output *output, uint8_t id,
                          const struct jpeg_quantizer *quantizer)
{
    put_segment(output, 0xdb, 1 + sizeof(quantizer->steps));
    put_bytes(output, &id, 1);
    put_bytes(output, quantizer->steps, sizeof(quantizer->steps));
}

static void put_huffman(struct jpeg_output *output, uint8_t id,
                        const struct jpeg_huffman *huffman)
{
    put_segment(output, 0xc4, 1 + sizeof(huffman->lengths) + huffman->count);
    put_bytes(output, &id, 1);
    put_bytes(output, huffman->lengths, sizeof(huffman->lengths));
    put_bytes(output, huffman->symbols, huffman->count);
}

static void put_frame_header(struct jpeg_output *output, int width,
                             int height)
{
    const uint8_t frame[] = {
        8, height >> 8, height & 0xff, width >> 8, width & 0xff,
        3, 1, 0x22, JPEG_LUMA, 2, 0x11, JPEG_CHROMA, 3, 0x11, JPEG_CHROMA,
    };
    static const uint8_t scan[] = { 3, 1, 0x00, 2, 0x11, 3, 0x11, 0, 63, 0 };

    put_segment(output, 0xc0, sizeof(frame));
    put_bytes(output, frame, sizeof(frame));
    for (int kind = 0; kind < JPEG_KINDS; kind++) {
        put_huffman(output, kind, &jpeg_dc_huffman[kind]);
        put_huffman(output, 0x10 | kind, &jpeg_ac_huffman[kind]);
    }
    put_segment(output, 0xda, sizeof(scan));
    put_bytes(output, scan, sizeof(scan));
}

void jpeg_begin(struct jpeg_encoder *encoder, struct jpeg_output *output,
                const struct jpeg_picture *picture)
{
    static const uint8_t start[] = { 0xff, 0xd8 };

    if (!jpeg_dc_codes[0][0])
        jpeg_tables_init();
    *encoder = (struct jpeg_encoder){
        .output = output, .width = picture->width, .height = picture->height,
        .free_bits = 32,
    };
    set_quantizer(&encoder->luma, JPEG_LUMA, picture->quality);
    set_quantizer(&encoder->chroma, JPEG_CHROMA, picture->quality);

    /* all that comes before the picture is under 800 bytes */
    output->used = 0;
    output->failed = output->size < JPEG_LEAST_OUTPUT;
    if (output->failed)
        return;
    put_bytes(output, start, sizeof(start));
    put_jfif(output);
    put_quantizer(output, JPEG_LUMA, &encoder->luma);
    put_quantizer(output, JPEG_CHROMA, &encoder->chroma);
    put_frame_header(output, picture->width, picture->height);
}

bool jpeg_end(struct jpeg_encoder *encoder)
{
    static const uint8_t end[] = { 0xff, 0xd9 };
    struct jpeg_output *output = encoder->output;
    int whole_bytes = (32 - encoder->free_bits + 7) / 8;
    /* the last byte is filled up with ones */
    uint32_t bits = encoder->bits |
                    (encoder->free_bits < 32
                     ? (1u << encoder->free_bits) - 1 : 0);

    if (output->failed)
        return false;
    make_room(output, 2 * sizeof(bits) + sizeof(end));
    for (int i = 0; i < whole_bytes; i++, bits <<= 8) {
        const uint8_t bytes[] = { bits >> 24, 0 };
        put_bytes(output, bytes, bytes[0] == 0xff ? 2 : 1);
    }
    put_bytes(output, end, sizeof(end));
    if (output->flush && !output->failed)
        output->failed = !output->flush(output);
    return !output->failed;
}
