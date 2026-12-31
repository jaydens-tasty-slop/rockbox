/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Anything at all as a code's cells, and as the bytes left after the error
 * correction, which a real code can hold as it likes */
#include <stdio.h>
#include <stdlib.h>
#include "../quirc/decode.c"

static struct quirc_code code;
static struct quirc_data data;

/* The text's end is inside, and nothing else was touched: ASan sees that */
static int bad_text(void)
{
    return data.payload_len < 0 || data.payload_len >= QUIRC_MAX_PAYLOAD ||
           data.payload[data.payload_len] != 0;
}

int main(void)
{
    int texts = 0, bad = 0;

    srand(1);
    for (int i = 0; i < 20000; i++) {
        for (unsigned k = 0; k < sizeof(code.cell_bitmap); k++)
            code.cell_bitmap[k] = rand() >> 8;
        code.size = i % 4 ? 17 + 4 * (rand() % 18) : rand() % 200 - 50;
        if (quirc_decode(&code, &data) == QUIRC_SUCCESS)
            bad += bad_text();
    }
    for (int i = 0; i < 300000; i++) {
        struct datastream stream = { .data = data.data };

        memset(&data, 0, sizeof(data));
        data.version = 1 + rand() % QUIRC_MAX_VERSION;
        stream.data_bits = rand() % (QUIRC_MAX_RAW * 8 + 1);
        for (int k = 0; k < (stream.data_bits + 7) / 8; k++)
            data.data[k] = rand() >> 8;
        /* start with each of the known kinds and a length that may be right */
        if (i % 3)
            data.data[0] = (1 << rand() % 4) << 4 | rand() % (i % 3 * 8);
        if (decode_payload(&data, &stream) == QUIRC_SUCCESS) {
            texts++;
            bad += bad_text();
        }
    }
    printf("%d texts from random bytes, %d BAD\n", texts, bad);
    return bad != 0 || texts < 1000;
}
