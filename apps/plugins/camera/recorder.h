/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Puts the camera's video and its sound into a file, and keeps them
 * together: a picture that is late or missing leaves a gap that is counted,
 * and a gap in the sound is filled with silence. */
#ifndef CAMERA_RECORDER_H
#define CAMERA_RECORDER_H

#include "avi_writer.h"
#include "device.h"

enum recorder_end {
    RECORDER_GOES_ON,
    RECORDER_CARD_FULL,
    RECORDER_FILE_FULL,         /* as large as a file should be */
};

/* `free_kib`: on the card. The camera is open for video. false: no file can
 * be made, or the camera doesn't begin. */
bool recorder_start(const char *path, const struct camera_mode *mode,
                    int quality, bool sound, uint32_t free_kib,
                    const struct avi_memory *memory);
bool recorder_is_on(void);
/* After camera_step(): is there a reason to stop? */
enum recorder_end recorder_check(void);
/* Tells the camera to stop, and completes the file. A file with nothing in
 * it is removed (AVI_EMPTY). */
enum avi_result recorder_stop(void);

int recorder_seconds(void);
uint32_t recorder_bytes(void);          /* of the file so far */

#endif
