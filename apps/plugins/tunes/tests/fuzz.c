/* SPDX-License-Identifier: GPL-2.0-or-later */
/* libFuzzer's damaged files, for the format that this is linked with. The
 * first ones it changes are written by seeds.c. */
#include "damage.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

/* The pictures are not tested */
void pattern_draw(void);
void pattern_draw(void)
{
}

void falling_draw(void);
void falling_draw(void)
{
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static bool is_started;

    if (!is_started)
        app_start(4 << 20);
    is_started = true;
    use_damaged_song(data, size);
    if (facts_wrong)
        abort();
    return 0;
}
