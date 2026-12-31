/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Random damage to a language's file, half of it with a right checksum. What
 * is used all the same has to have its texts inside. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sample.h"

static void damage(struct sample_file *file)
{
    for (int changes = 1 + rand() % 4; changes > 0; changes--)
        file->bytes[rand() % file->size] = rand() % 3 ? rand() : 0xff;
    if (rand() % 4 == 0)
        file->size = rand() % (file->size + 1);
}

/* The index is right, so that the part is looked at */
static void damage_part(struct sample_file *file)
{
    const struct sample_file good = *file;
    size_t start = (unsigned char *)sample_part(file) - file->bytes;

    damage(file);
    file->size = good.size;
    memcpy(file->bytes, good.bytes, start);
    sample_seal(file);
}

int main(int count, char **arguments)
{
    const struct sample_file good = sample_load();
    time_t end = time(NULL) + (count > 1 ? atoi(arguments[1]) : 10);
    long rounds = 0, used = 0;

    srand(time(NULL));
    for (; time(NULL) < end; rounds++) {
        struct sample_file file = good;

        if (rounds % 2)
            damage(&file);
        else
            damage_part(&file);
        const struct ui_texts_part *part = sample_read(&file, 1 + rand() % 2048);
        if (!part)
            continue;
        used++;
        if (!sample_texts_are_inside(part)) {
            printf("FAILED: a text outside its part\n");
            return 1;
        }
    }
    printf("%ld damaged files, %ld of them could be used\n", rounds, used);
    return 0;
}
