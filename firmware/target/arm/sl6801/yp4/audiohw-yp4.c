/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6806 volume: the audio block's level field (pcm-yp4.c), signed, 0.75 dB
 * a step, 0x1ff the loudest step below 0 dB (measured, Y4-F-0139). Rockbox's
 * 0 dB is YP4_LEVEL_0DB, the level at stock's volume 100 (Y4-F-0133); the
 * floor is its own step (-74 dB, 0x19b). Level 0 is 0 dB, not silent, and
 * 0x001..0x0ff may be gain (Y4-F-0205): neither is written. On battery a
 * 0 dBFS sine at 0x1fe reads 1% distortion on a line input, 0.4% from
 * -3 dBFS (measured); with USB in, into a grounded input, it clips from
 * 12 dB lower (Y4-F-0139): the USB connection, not this top. */
#include "config.h"
#include "audiohw.h"
#include "audio.h"
#include "pcm-yp3.h"
#if INPUT_SRC_CAPS != 0
#include "capture-yp3.h"
#endif

static unsigned level_for(int cb)
{
    if (cb < SL6806_VOLUME_MIN_CB)
        cb = SL6806_VOLUME_MIN_CB;
    if (cb > 0)
        cb = 0;
    return YP4_LEVEL_0DB - (unsigned)((-cb * 2 + 7) / 15);  /* 7.5 cB steps */
}

void audiohw_set_volume(int vol_l, int vol_r)
{
    yp4_audio_levels(level_for(vol_l), level_for(vol_r));
}

/* The block opens with the sink (pcm-yp4.c) and stays open: it opens at
 * the floor until the settings set the volume. */
void audiohw_preinit(void)
{
    audiohw_set_volume(SL6806_VOLUME_MIN_CB, SL6806_VOLUME_MIN_CB);
}

void audiohw_postinit(void) { }

void audiohw_close(void) { }

void audiohw_set_frequency(int fsel)
{
    (void)fsel;
}

#ifdef HAVE_RECORDING
void audiohw_set_recvol(int left, int right, int type)
{
    if (type == AUDIO_GAIN_LINEIN)
        yp3_capture_set_gain(left, right);
#if INPUT_SRC_CAPS & SRC_CAP_MIC
    else if (type == AUDIO_GAIN_MIC)
        yp3_capture_set_mic_gain(left);
#endif
}
#endif

#if INPUT_SRC_CAPS != 0
/* The tuner is heard through the capture and the mixer (yp3/capture-yp3.c) */
void audio_set_output_source(int source)
{
    (void)source;
}
#endif
