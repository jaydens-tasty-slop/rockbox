/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Lark on-chip DAC: clocks, reference, output stage power-up and sample rate.
 * pcm-lark.c feeds it. Register facts: lark.h.
 * The analog control words' bits are not named; the values below are the
 * hardware's power-up configuration.
 *
 * NOT FROM A DATASHEET: the registers, values and order come from the Lark
 * clean room's facts (L-F-0001 to L-F-0011, L-F-0035) and from measurement
 * on the players, as lark.h's do.
 */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "audiohw.h"
#include "pcm_sw_volume.h"
#include "gpio-lark.h"
#include "dac-lark.h"
#include "devlog.h"

/* The audio reference, LARK_REF_LDO_CTL, at its running value: on (bit 0),
 * bits 3:2 = 3, 9:6 = 0xf, 11:10 = 1 (not decoded), bit 19 clear. No charge
 * time is known to be needed before the outputs connect. */
#define REF_FIELDS          0x80fcfu
#define REF_RUN             0x007cdu

/* The output stage connected and idle, both channels: the board's values
 * (LARK_DAC_A0_CONNECTED, LARK_DAC_A1_CONNECTED in its config). ANALOG1 bits
 * 16 and 17 connect left and right; ANALOG0's bits are not decoded beyond
 * LARK_DAC_A0_MUTE. ANALOG2 keeps its reset value. */
#define A0_CONNECTED        LARK_DAC_A0_CONNECTED
#define A1_CONNECTED        LARK_DAC_A1_CONNECTED

static unsigned long dac_rate = 44100;  /* the built-in sink's */

static void audio_pll_set(unsigned long rate)
{
    uint32_t pll = rate % 11025 ? LARK_AUDIO_PLL_48 : LARK_AUDIO_PLL_44;
    LARK_AUDIO_PLL0 = (LARK_AUDIO_PLL0 & ~LARK_AUDIO_PLL_MASK) | pll;
}

/* The built-in sink keeps its configured rate while another sink plays
 * (Bluetooth), and nothing then sets the PLL for the ADC: a recording after
 * 48 kHz playback ran at 48 kHz, counted as 44.1 (26 s in 23.9) */
void lark_audio_pll_capture(bool on)
{
    audio_pll_set(on ? 44100 : dac_rate);
}

void lark_dac_set_rate(unsigned long rate)
{
    dac_rate = rate;
    audio_pll_set(rate);
    /* both rates: the audio PLL / 4, digital path rate setting 2 */
    LARK_CLK_DAC = (LARK_CLK_DAC & ~LARK_CLK_DAC_DIV_MASK) | LARK_CLK_DAC_DIV_OSR2;
    LARK_DAC_DIGCTL = (LARK_DAC_DIGCTL & ~LARK_DAC_DIGCTL_CFG_MASK) |
                      LARK_DAC_DIGCTL_OSR2 | LARK_DAC_DIGCTL_RUN;
}

void lark_dac_init(void)
{
    lark_module_start(LARK_MODULE_DAC);
    lark_module_start(LARK_MODULE_ADC);     /* holds the reference */
    LARK_REF_LDO_CTL = (LARK_REF_LDO_CTL & ~REF_FIELDS) | REF_RUN;
    lark_dac_set_rate(44100);
    /* PCM buffer thresholds */
    LARK_DAC_PCMCTL = (LARK_DAC_PCMCTL & ~LARK_DAC_PCMCTL_CFG_MASK) |
                      LARK_DAC_PCMCTL_CFG;
    LARK_DAC_THR_HE = LARK_DAC_THR_HE_INIT;
    LARK_DAC_THR_HF = LARK_DAC_THR_HF_INIT;
    LARK_DAC_PCMSTAT |= LARK_DAC_PCMSTAT_INIT;
    LARK_DAC_VOL_L &= ~LARK_DAC_VOL_FADE;
    LARK_DAC_VOL_R &= ~LARK_DAC_VOL_FADE;
}

/* Volume in the DAC's own level (pcm-lark.c's sink takes no software
 * volume), in centibels; the lowest setting mutes the output stage (from
 * stock firmware). They are kept here and applied once the output stage
 * is up. */
static int volume_l = LARK_VOLUME_DEFAULT, volume_r = LARK_VOLUME_DEFAULT;
static bool powered;

static uint32_t dac_level(int cb)
{
    int level = LARK_DAC_VOL_0DB + (cb * 4 - 7) / 15;  /* 3.75 cB steps */
    return MAX(1, MIN(level, (int)LARK_DAC_VOL_0DB));
}

static void apply_volume(void)
{
    LARK_DAC_VOL_L = (LARK_DAC_VOL_L & ~LARK_DAC_VOL_LEVEL) | dac_level(volume_l);
    LARK_DAC_VOL_R = (LARK_DAC_VOL_R & ~LARK_DAC_VOL_LEVEL) | dac_level(volume_r);
    if (volume_l <= LARK_VOLUME_MIN && volume_r <= LARK_VOLUME_MIN)
        LARK_DAC_ANALOG0 |= LARK_DAC_A0_MUTE;
    else
        LARK_DAC_ANALOG0 &= ~LARK_DAC_A0_MUTE;
}

/* Output stage power-up: the analog supply's bit 4 cleared (no sound with
 * it set), FIFO0 clocked and feeding the digital path, and the stage put
 * straight into its connected state. A cold power-up thumps (about -11 dBFS
 * peak at Line In, settling over seconds; stock's boot measures the same).
 * Connecting at power-up rather than at the first stream keeps a 3.4 kHz
 * idle tone off the output (measured). */
void lark_dac_power_up(void)
{
    LARK_AVDDLDO_CTL &= ~LARK_AVDDLDO_BIT4;
    LARK_CLK_DAC |= LARK_CLK_DAC_FIFO;
    LARK_DAC_DIGCTL = (LARK_DAC_DIGCTL | LARK_DAC_DIGCTL_FIFO0) &
                      ~LARK_DAC_DIGCTL_FIFO1;
    LARK_DAC_ANALOG0 = A0_CONNECTED;
    LARK_DAC_ANALOG1 = A1_CONNECTED;
    powered = true;
    apply_volume();
    dev_log("dac: powered up");
}

void lark_dac_dma_mode(void)
{
    LARK_DAC_FIFOCTL = (LARK_DAC_FIFOCTL & ~LARK_DAC_FIFO0_MASK) |
                       LARK_DAC_FIFO0_DMA16;
}

void audiohw_set_volume(int vol_l, int vol_r)
{
    volume_l = vol_l;
    volume_r = vol_r;
    if (powered)
        apply_volume();
    /* the Bluetooth sink's software volume */
    pcm_set_master_volume(vol_l <= LARK_VOLUME_MIN ? PCM_MUTE_LEVEL : vol_l,
                          vol_r <= LARK_VOLUME_MIN ? PCM_MUTE_LEVEL : vol_r);
}

/* Power-off: mute the output stage */
void audiohw_close(void)
{
    powered = false;
    LARK_DAC_ANALOG0 |= LARK_DAC_A0_MUTE;
}

#ifdef HAVE_SPEAKER
/* The speaker's amplifier is on only while the DAC plays, as the setting
 * allows: idle it hisses and draws power. A second's grace after a stop
 * keeps track skips and key beeps from switching it each time. */
static bool speaker_enabled, dac_playing;
static struct timeout amp_off_tmo;

static int amp_off_cb(struct timeout *tmo)
{
    (void)tmo;
    if (!dac_playing)
        lark_speaker_amp(false);
    return 0;
}

void lark_dac_playing(bool playing)
{
    int old = disable_irq_save();
    dac_playing = playing;
    if (playing) {
        timeout_cancel(&amp_off_tmo);
        if (speaker_enabled)
            lark_speaker_amp(true);
    } else if (speaker_enabled) {
        timeout_register(&amp_off_tmo, amp_off_cb, HZ, 0);
    }
    restore_irq(old);
}

/* The speaker setting (audio_enable_speaker: "auto" is off while
 * headphones_inserted()) */
void audiohw_enable_speaker(bool on)
{
    int old = disable_irq_save();
    speaker_enabled = on;
    if (!on)
        timeout_cancel(&amp_off_tmo);
    lark_speaker_amp(on && dac_playing);
    restore_irq(old);
}
#endif /* HAVE_SPEAKER */
