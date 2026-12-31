/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include "plugin.h"
#include "sample.h"
#include "plugintexts/sample_english.h"
#include "crc32.h"

static const struct test_api api = {
    .read = read, .lseek = lseek, .memcmp = memcmp, .crc_32r = crc_32r,
};
const struct test_api *rb = &api;

/* The table has it; ui_texts.c isn't in these tests */
void ui_texts_load(const struct ui_text_table *app_texts)
{
    (void)app_texts;
}

/* Of its own size, so that a read beyond its end is noticed */
static char *memory;

struct sample_file sample_load(void)
{
    struct sample_file file;
    FILE *in = fopen(SAMPLE_FILE, "rb");

    if (!in) {
        perror(SAMPLE_FILE);
        exit(1);
    }
    file.size = fread(file.bytes, 1, sizeof(file.bytes), in);
    fclose(in);
    return file;
}

struct ui_texts_part *sample_part(struct sample_file *file)
{
    return (void *)(file->bytes + sizeof(struct ui_texts_file_header) +
                    sizeof(struct ui_texts_place));
}

void sample_seal(struct sample_file *file)
{
    struct ui_texts_part *part = sample_part(file);
    const unsigned char *checked =
        (const unsigned char *)part + UI_TEXTS_CHECKED_FROM;

    part->checksum = crc_32r(checked, file->bytes + file->size - checked,
                             0xffffffff);
}

const struct ui_texts_part *sample_read(const struct sample_file *file,
                                        size_t memory_size)
{
    struct ui_texts_memory free_memory;
    FILE *card = tmpfile();

    fwrite(file->bytes, 1, file->size, card);
    fflush(card);
    free(memory);
    memory = malloc(memory_size ? memory_size : 1);
    free_memory = (struct ui_texts_memory){ memory, memory_size };
    const struct ui_texts_part *part =
        ui_texts_read(fileno(card), &sample_texts, &free_memory);
    fclose(card);
    return part;
}

bool sample_texts_are_inside(const struct ui_texts_part *part)
{
    const char *end = ui_texts_part_texts(part) + part->text_bytes;

    for (int i = 0; i < part->count; i++) {
        const char *text = ui_texts_part_text(part, i);
        if (text && text + strlen(text) >= end)
            return false;
    }
    return true;
}
