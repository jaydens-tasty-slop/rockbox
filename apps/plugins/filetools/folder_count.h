/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What is in a folder and everything below it, counted in small steps. */
#ifndef FILETOOLS_FOLDER_COUNT_H
#define FILETOOLS_FOLDER_COUNT_H

#include "largest.h"

struct folder_count {
    uint32_t files, folders;
    uint64_t bytes;
    uint32_t kinds[KIND_COUNT];     /* files of each kind */
    int not_counted;                /* folders that can't be read, and what
                                     * has too long a path */
    bool complete;
    struct largest largest;         /* of what is in the folder itself: files,
                                     * and folders with all they hold */
};

/* One runs at a time. false: it can't be opened */
bool folder_count_start(struct folder_count *count, const char *path);
/* false: finished */
bool folder_count_step(void);
/* At any time, also when none runs */
void folder_count_stop(void);
bool folder_count_is_running(void);

#endif
