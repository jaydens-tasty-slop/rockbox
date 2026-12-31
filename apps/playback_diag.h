/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PLAYBACK_DIAG_H
#define PLAYBACK_DIAG_H
/* The diagnostic log (HAVE_PLAYBACK_DIAG, setting "playback diagnostics"):
 * a text file on the card with a line for each track's start and end, for
 * files that did not play, and for trouble while playing: PCM underruns,
 * the file data running late, the Bluetooth link falling behind. Not a
 * development tool: users of a release turn it on and send the file.
 *
 * playback.c, pcmbuf.c and buffering.c report to it. Lines collect in a
 * small buffer that exists only while the log is on, and the buffering
 * thread writes them out once the file buffer is full, so nothing here
 * makes the codec or the output wait for the card. */
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
#include "config.h"
#include "metadata.h"

/* Why a track ends */
enum playback_diag_end {
    DIAG_END_NONE = 0,
    DIAG_END_PLAYED,        /* the codec reached the end */
    DIAG_END_CODEC_ERROR,
    DIAG_END_SKIPPED,       /* by the user */
    DIAG_END_REPLACED,      /* another track or playlist was started */
    DIAG_END_STOPPED,
};

#ifdef HAVE_PLAYBACK_DIAG
#define PLAYBACK_DIAG_FILE ROCKBOX_DIR "/playback-diag.txt"

/* The log is on; the calls below do nothing while it is off */
extern bool playback_diag_on;

/* Follow the setting. UI thread */
void playback_diag_enable(bool on);

/* A track became the one heard. ID3: playback's own playing entry, which
 * stays valid; FILESIZE: the whole file's, < 0 while the file is not open:
 * playback_diag_track_loaded() then tells it */
void playback_diag_track_start(const struct mp3entry *id3, off_t filesize);
void playback_diag_track_loaded(off_t filesize);
/* It is over; why, playback_diag_ending() said before */
void playback_diag_track_end(const struct mp3entry *id3);
void playback_diag_ending(enum playback_diag_end why);
/* A file that could not be played, or not to its end. A development build
 * says so in its log too, with this one off */
void playback_diag_failed(const char *path, const char *why);

/* Called regularly by the buffering thread with nothing left to read:
 * reports trouble once a minute, then writes the lines out */
void playback_diag_poll(void);
/* Playback stopped or did not start: writes the lines out, on the audio
 * thread, and gives a card that failed another chance */
void playback_diag_stopped(void);

/* From the PCM interrupt: no chunk was ready (TRACK_END: after a track's
 * last one), a chunk was played, playback stopped the output */
void playback_diag_pcm_starved(bool track_end);
void playback_diag_pcm_fed(void);
void playback_diag_pcm_stopped(void);

/* From the codec's reads: a wait for file data begins or ends, and the
 * bytes ready ahead of the codec while the file is not all in */
void playback_diag_file_wait(bool waiting);
void playback_diag_file_ahead(size_t bytes);
#else
/* Nothing, but the arguments count as used */
static inline void playback_diag_track_end(const struct mp3entry *id3)
    { (void)id3; }
static inline void playback_diag_ending(enum playback_diag_end why)
    { (void)why; }
static inline void playback_diag_failed(const char *path, const char *why)
    { (void)path; (void)why; }
static inline void playback_diag_stopped(void) { }
static inline void playback_diag_file_wait(bool waiting)
    { (void)waiting; }
static inline void playback_diag_file_ahead(size_t bytes)
    { (void)bytes; }
#endif /* HAVE_PLAYBACK_DIAG */

#endif /* PLAYBACK_DIAG_H */
