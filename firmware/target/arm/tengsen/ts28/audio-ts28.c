/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * TS28 speaker: its amplifier's enable is GPIO54, high: on (L-F-0034;
 * measured 2026-11-19: with it high the webcam's mic hears the tone 35 dB
 * up, with the pin as the boot chain leaves it, nothing). The headphone
 * jack doesn't cut the speaker: the speaker setting's "auto", the default,
 * turns it off while headphones_inserted() (button-ts28.c) says so.
 * audiohw-lark.c switches it on only while the DAC plays.
 */
#include "config.h"
#include "system.h"
#include "gpio-lark.h"
#include "dac-lark.h"
#ifdef LARK_DEV
#include <string.h>
#include "devlog.h"
#endif

void lark_speaker_amp(bool on)
{
#ifdef LARK_DEV
    /* Run setting speaker=0 (unattended runs, someone asleep nearby): the
     * amplifier stays off whatever the setting, the menus or a .cfg say.
     * dev_config() searches a copy in RAM: safe from the PCM interrupt */
    static int held_off = -1;
    if (held_off < 0) {
        char v[4];
        held_off = dev_config("speaker", v, sizeof v) && !strcmp(v, "0");
    }
    if (held_off)
        on = false;
#endif
    lark_gpio_output(LARK_PAD_AUDIO, PIN_AMP, on);
}
