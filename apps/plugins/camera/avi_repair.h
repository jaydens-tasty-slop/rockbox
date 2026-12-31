/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Completes a video that was never finished: the player stopped, or the card
 * was full. What was cut off at its end is taken away, and it gets its index
 * and its lengths. */
#ifndef CAMERA_AVI_REPAIR_H
#define CAMERA_AVI_REPAIR_H

#include "avi_writer.h"

struct avi_repair {
    struct avi_writer writer;           /* for the index */
    struct avi_memory memory;
    int file;                           /* to read */
    uint32_t file_size, position, movie_end;
    uint32_t lines;                     /* of the index */
    enum { REPAIR_LOOKS, REPAIR_INDEXES } stage;
};

/* What a video of ours says about itself. false: it isn't one. *pictures is
 * 0 if it was never finished. */
bool avi_read_info(const char *path, struct avi_format *format,
                   uint32_t *pictures);

/* In steps, for a long file; false: it can't be */
bool avi_repair_begin(struct avi_repair *repair, const char *path,
                      const struct avi_memory *memory);
/* true: it is done, and *result says how it went. The file of a video with
 * no picture in it (AVI_EMPTY) is left as it is. */
bool avi_repair_step(struct avi_repair *repair, enum avi_result *result);
/* So far, of 1000 */
int avi_repair_progress(const struct avi_repair *repair);
/* Give it up between two steps: it can be done again */
void avi_repair_cancel(struct avi_repair *repair);

/* All at once */
enum avi_result avi_repair_all(const char *path,
                               const struct avi_memory *memory);

#endif
