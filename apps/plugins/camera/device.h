/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The camera, as the app sees it: something that makes JPEG pictures by
 * itself and shows what it sees in the framebuffer. A driver takes the place
 * of the simulated one (sim/device.c) by having these functions.
 *
 * All of them are called from the app's thread, and the driver calls the
 * app's functions (struct camera_output) only from within camera_still() and
 * camera_step(). So nothing here has to be locked, and what the driver holds
 * in its own buffers while the app writes to the card is its own matter: if
 * they are full, a picture is lost, and the times of the next ones say so. */
#ifndef CAMERA_DEVICE_H
#define CAMERA_DEVICE_H

#include "lib/ui/ui_rect.h"

enum camera_use { CAMERA_STILLS, CAMERA_VIDEO, CAMERA_USES };

struct camera_mode {
    short width, height;
    /* Of a video: the most it gives. Fewer may come. */
    short frames_per_second;
};

enum camera_result {
    CAMERA_OK,
    CAMERA_MISSING,             /* this player has none, or it is dead */
    CAMERA_STOPPED,             /* one of the app's functions said no */
    CAMERA_TOO_LARGE,           /* a still needs more memory than there is:
                                 * a lower quality may help */
    CAMERA_FAILED,              /* close it; opening it again may help */
};

/* Where pictures and sound go. All return false to stop: the card is full. */
struct camera_output {
    void *context;
    /* Video only: a picture begins that was taken so long after the video
     * began */
    bool (*begin)(void *context, int milliseconds);
    /* The next bytes of a JPEG file, any number of them. The first piece
     * starts with the file's first bytes, 0xFF 0xD8, whoever made the header,
     * and may be nothing but the header. */
    bool (*piece)(void *context, const void *bytes, size_t size);
    /* The picture had so many bytes. whole: false: it broke off. */
    bool (*end)(void *context, size_t bytes, bool whole);
    /* Video only: sound of one channel, never between begin and end. The
     * time is the first sample's, on the pictures' clock. */
    bool (*sound)(void *context, const int16_t *samples, int count,
                  int milliseconds);
};

/* What it can do, the usual one first; 0: there is no camera. It needn't be
 * open. */
int camera_modes(enum camera_use use, const struct camera_mode **modes);
/* Samples a second of a video's sound; 0: it records none */
int camera_sound_rate(void);
/* false: it takes the qualities below, but they make no difference, so the
 * app doesn't offer them */
bool camera_has_quality(enum camera_use use);
/* How much of the player's audio memory it needs while it is open */
size_t camera_memory(void);

/* Switch it on. `memory` is camera_memory() bytes, aligned to 32. The
 * pictures of the first moments, which are too dark or have the wrong
 * colours, are the driver's to leave out. */
enum camera_result camera_open(enum camera_use use,
                               const struct camera_mode *mode, void *memory);
/* Off, its clock and power too. Allowed at any time, also twice. */
void camera_close(void);

/* From now on the camera writes what it sees into these rows of the
 * framebuffer, scaled to fill them, and nowhere else. They are as wide as
 * the screen (x is 0, w LCD_WIDTH): the hardware leaves no gap between rows.
 * If the picture has another shape, its middle is shown and as much is cut
 * off on one side as on the other: a circle stays round. The app draws
 * nothing there (struct ui_screen's lent_rows()). An empty rectangle: nothing
 * more is written once this has returned.
 *
 * It may need the memory of plugins and codecs for it: arena.h. */
void camera_preview(struct rect area);

/* Called often: goes on with the preview and the video, and doesn't wait.
 * *has_picture: there is a new one in the framebuffer, and it stays as it is
 * until the next call. The app may read it, then draw marks on it, and sends
 * the rows to the LCD. */
enum camera_result camera_step(bool *has_picture);

/* Take one picture, from now to its last piece, about a second. quality:
 * 1..100. The app has ended the preview before, and begins it again.
 * The picture may be made, and lie until it is handed over, in the
 * framebuffer and in the memory of plugins and codecs (arena.h). Until this
 * returns, also while its functions are called, the app writes to neither:
 * what it needs is in its own memory, below both. Then it draws its whole
 * screen again. Rockbox's own messages wait too: they come through
 * the button queue, which is read only afterwards. */
enum camera_result camera_still(int quality,
                                const struct camera_output *output);

/* camera_step() gives the output pictures and, if wanted, sound, until
 * camera_video_end(), which may still give what is left. */
enum camera_result camera_video_begin(int quality, bool sound,
                                      const struct camera_output *output);
void camera_video_end(void);

#endif
