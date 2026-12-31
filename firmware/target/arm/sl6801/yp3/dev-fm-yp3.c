/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Dev shell commands for the tuner and the capture (dev-fm-yp3.h) */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "backlight.h"
#include "pcm.h"
#include "pcm-internal.h"
#include "pcm_mixer.h"
#include "tuner.h"
#include "fmradio_i2c.h"
#include "dev-yp3.h"
#include "pcm-yp3.h"
#include "capture-yp3.h"
#include "dev-fm-yp3.h"
#include <string.h>
#include <stdlib.h>

bool yp3_dev_fm(char *arg)
{
    /* fm KHZ: tune and unmute; fm off: sleep the tuner */
    if (!strcmp(arg, "off")) {
        yp3_capture_stop();
        tuner_set(RADIO_MUTE, 1);
        tuner_set(RADIO_SLEEP, 1);
        return true;
    }
    tuner_set(RADIO_SLEEP, 0);
    tuner_set(RADIO_FREQUENCY, atoi(arg) * 1000);
    tuner_set(RADIO_MUTE, 0);
    yp3_capture_start();
    backlight_on();
    sleep(HZ / 5);
    dev_log("fm present=%d tuned=%d stereo=%d rssi=%d",
            tuner_get(RADIO_PRESENT), tuner_get(RADIO_TUNED),
            tuner_get(RADIO_STEREO), tuner_get(RADIO_RSSI));
    return true;
}

bool yp3_dev_fmregs(char *arg)
{
    /* RDA sequential read starts at 0x0A: STC/SF/ST/READCHAN, RSSI/FM_TRUE */
    (void)arg;
    unsigned char rx[4] = { 0 };
    int r = fmradio_i2c_read(0x20, rx, 4);
    unsigned a = rx[0] << 8 | rx[1], b = rx[2] << 8 | rx[3];
    dev_log("fmregs r=%d 0A=%04x (stc=%u sf=%u st=%u chan=%u) 0B=%04x "
            "(rssi=%u true=%u)",
            r, a, a >> 14 & 1, a >> 13 & 1, a >> 10 & 1, a & 0x3ff, b,
            b >> 9, b >> 8 & 1);
    return true;
}

bool yp3_dev_fmgain(char *arg)
{
    /* fmgain N: line-in (aux) gain code 0..31 for both channels */
    yp3_capture_set_gain(atoi(arg), atoi(arg));
    return true;
}

bool yp3_dev_micgain(char *arg)
{
    /* micgain N: mic gain code 0..127 for the next captures */
    yp3_capture_set_mic_gain(atoi(arg));
    return true;
}

bool yp3_dev_fmmon(char *arg)
{
    (void)arg;
    int pl, pr, al, ar;
    yp3_capture_levels(&pl, &pr, &al, &ar);
    dev_log("capture periods=%lu consumed=%lu over=%lu under=%lu peak %d/%d "
            "avg %d/%d",
            yp3_capture_stats.periods, yp3_capture_stats.consumed,
            yp3_capture_stats.overruns, yp3_capture_stats.underruns,
            pl, pr, al, ar);
#if SL6801_CHIP == 6806
    dev_log("mixer chan=%d pcm playing=%d",
            (int)mixer_channel_status(PCM_MIXER_CHAN_PLAYBACK),
            pcm_is_playing());
#else
    dev_log("mixer chan=%d pcm playing=%d dac periods=%lu",
            (int)mixer_channel_status(PCM_MIXER_CHAN_PLAYBACK),
            pcm_is_playing(), (unsigned long)yp3_pcm_completed_periods());
#endif
    /* since the last fmmon */
    unsigned long last = yp3_capture_stats.last_us;
    dev_log("mixer gaps: longest %lu ms, %lu over two periods, last call "
            "%lu ms ago",
            yp3_capture_stats.gap_max_us / 1000, yp3_capture_stats.late,
            last ? (*(volatile unsigned long *)SL6801_COUNTER_LO - last) /
                   1000 : 0);
    yp3_capture_stats.gap_max_us = 0;
    yp3_capture_stats.late = 0;
    return true;
}
