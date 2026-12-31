/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Any bytes as files on the card, with little memory: the store reads them,
 * looks at the days and the texts, and changes an event. */
#include "support.h"
#include "../store.h"

/* The first byte says what kind of file, the second how much memory there
 * is; the rest is the file */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const char *const files[] = {
        MEMO_FILE, EVENTS_FILE, IMPORT_DIR "/a.ics"
    };
    static const struct zone zones[] = {
        { false, 0, 0 }, { true, -300, SUMMER_NORTH_AMERICA },
        { true, 840, SUMMER_EUROPE },
    };
    static struct occurrence list[50];
    static uint8_t marks[42];
    static bool is_ready;
    char *memory;
    size_t memory_size;

    if (size < 2)
        return 0;
    if (!is_ready) {
        char directory[40];
        snprintf(directory, sizeof(directory), "/dev/shm/calfuzz-%d",
                 getpid());
        set_card(directory);
        is_ready = true;
    }
    for (int i = 0; i < 3; i++)
        remove_card_file(files[i]);
    write_card_file(files[data[0] % 3], data + 2, size - 2);

    /* exactly so much, so that a byte beyond it is seen */
    memory_size = 16 + data[1] * 8;
    memory = malloc(memory_size);
    store_open(memory, memory_size, 20809);
    store_start_loading(&zones[data[0] / 3 % 3]);
    while (store_load(10))
        ;
    int count = store_collect(20800, LAST_DAY, list, 50);
    for (int i = 1; i < count; i++)
        if (list[i].day < list[i - 1].day)
            abort();
    store_mark_days(20800, 42, marks);
    store_mark_days(FIRST_DAY - 5, 42, marks);
    store_mark_days(LAST_DAY - 30, 42, marks);
    for (int i = 0; i < store_event_count() && i < 20; i++)
        if (!store_read(i))
            abort();
    if (store_event_count() && event_is_own(0)) {
        static struct item item;
        item = *store_read(0);
        int before = store_event_count();
        if (store_delete(0) != UI_FILE_SAVED ||
            store_event_count() != before - 1)
            abort();
        item.repeat = repeat_from_choice(REPEAT_MONTHLY,
                                         date_from_day(item.start.day));
        if (store_add(&item) != UI_FILE_SAVED)
            abort();
    }
    store_close();
    free(memory);
    return 0;
}
