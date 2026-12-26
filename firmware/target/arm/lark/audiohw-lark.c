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
    /* The reference on. The quiet power-up brings it up itself, with a
     * charge step if it is off, so there it stays as found until then. */
#ifndef LARK_DAC_QUIET_POWER_UP
    LARK_REF_LDO_CTL = (LARK_REF_LDO_CTL & ~REF_FIELDS) | REF_RUN;
#endif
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

#ifdef LARK_DAC_QUIET_POWER_UP
/* The quiet power-up, for a player where boots with the plain one are heard
 * noisy in headphones (LARK_DAC_QUIET_POWER_UP in its config). Once per
 * boot, before the stage is first connected, the reference comes up and the
 * output stage is stepped up while FIFO0 plays full-scale ramps from the CPU
 * at 48 kHz; then the plain power-up connects it with the driver's own
 * values. The values, order and waits are the clean room's facts. The
 * analog bits are not decoded beyond LARK_DAC_A0_MUTE, REF_ON and ANALOG1's
 * connect bits (16 and 17), so they stay plain hex. Each set or clear is
 * its own write, as the sequence was tested; whether that matters is not
 * known. */

#define REF_ON              0x00001u    /* LARK_REF_LDO_CTL: the reference on */

/* Full scale in FIFO0's 32-bit MSB-aligned words */
#define FULL_POS            0x7fffff00u
#define FULL_NEG            0x80000100u

/* None of the waits was timed. FIFO0 should empty at the 48 kHz frame rate;
 * its depth is not known, but its count field is 12 bits, and even 4095
 * frames take only 85 ms. A FIFO wait past 100 ms means it has stalled: the
 * ramps stop there and the plain power-up follows. */
#define FIFO_TIMEOUT_US     100000u
/* A level written with the fade off should arrive soon: 20 ms is ~1000
 * samples at 48 kHz. The sequence was tested with bounded level waits that
 * went on at the bound, so these do too. */
#define VOL_TIMEOUT_US      20000u

static bool quiet_done;

static bool fifo_room(void)    /* for a frame */
{
    return (LARK_DAC_PCMSTAT & LARK_DAC_PCM_ROOM) &&
           (LARK_DAC_STAT & LARK_DAC_STAT_ROOM);
}

static bool fifo_drained(void)
{
    return (LARK_DAC_PCMSTAT & LARK_DAC_PCM_COUNT) == LARK_DAC_PCM_EMPTY;
}

static bool fifo_wait(bool (*ready)(void))
{
    uint32_t start = lark_usec();
    while (!ready())
        if (lark_usec() - start >= FIFO_TIMEOUT_US)
            return false;
    return true;
}

/* A short burst of COUNT words, no room test */
static void fifo_fill(uint32_t word, int count)
{
    while (count--)
        LARK_DAC_FIFO0 = word;
}

/* FRAMES frames from 0 by STEP, the same word left and right, each after a
 * room test */
static bool fifo_ramp(int32_t step, int frames)
{
    uint32_t word = 0;
    while (frames--) {
        if (!fifo_wait(fifo_room))
            return false;
        LARK_DAC_FIFO0 = word;
        LARK_DAC_FIFO0 = word;
        word += (uint32_t)step;
    }
    return true;
}

/* VOL (LARK_DAC_VOL_L or _R) to 0 dB, its other fields kept. DONE reads 1
 * once a written level has been reached and is cleared by writing it back
 * as 1, as any read-modify-write of the register does. A stale DONE goes
 * first; a level already at 0 dB is not rewritten, as whether DONE follows
 * a write that changes nothing is not known. */
static void vol_set_0db(volatile unsigned long *vol)
{
    uint32_t start = lark_usec();
    while ((*vol & LARK_DAC_VOL_DONE) && lark_usec() - start < VOL_TIMEOUT_US)
        *vol |= LARK_DAC_VOL_DONE;
    if ((*vol & LARK_DAC_VOL_LEVEL) == LARK_DAC_VOL_0DB)
        return;
    *vol = (*vol & ~LARK_DAC_VOL_LEVEL) | LARK_DAC_VOL_0DB;
    start = lark_usec();
    while (!(*vol & LARK_DAC_VOL_DONE))
        if (lark_usec() - start >= VOL_TIMEOUT_US)
            return;
    *vol |= LARK_DAC_VOL_DONE;
}

/* The reference up from whatever the boot left. Bit 19 is set only while it
 * comes up; bit 1 is pulsed for 10 ms only if it was off (a fast charge, the
 * facts call it; not decoded). Bits 11:10 stay as found: REF_RUN sets them
 * afterwards. */
static void ref_power_up(void)
{
    bool was_on = LARK_REF_LDO_CTL & REF_ON;

    /* bits 3:2 = 0, 9:6 = 0xf, 18 = 0, 19 = 1 */
    LARK_REF_LDO_CTL = (LARK_REF_LDO_CTL & ~0xc03ccu) | 0x803c0u;
    LARK_REF_LDO_CTL |= REF_ON;
    if (!was_on) {
        LARK_REF_LDO_CTL |= 0x2u;
        udelay(10000);
        LARK_REF_LDO_CTL &= ~0x2u;
    }
    udelay(1000);
    /* bits 3:2 = 3, 18 = 0, 19 = 0 */
    LARK_REF_LDO_CTL = (LARK_REF_LDO_CTL & ~0xc000cu) | 0xcu;
}

/* The ramps through FIFO0, with the stage's bits stepped between them: full
 * scale held, down to negative full scale, up at half the step to positive
 * full scale, then silence. False if FIFO0 stalled. */
static bool ramp_output(void)
{
    LARK_DAC_FIFOCTL = LARK_DAC_FIFO0_CPU;  /* the whole register */
    LARK_DAC_ANALOG1 |= 0x00400000u;
    LARK_DAC_ANALOG1 |= 0x00800000u;
    fifo_fill(FULL_POS, 8);
    udelay(2000);
    LARK_DAC_ANALOG1 |= 0x00000005u;
    LARK_DAC_ANALOG1 |= 0x00005000u;
    fifo_fill(FULL_POS, 8);
    udelay(2000);
    LARK_DAC_ANALOG1 |= 0x00000028u;
    LARK_DAC_ANALOG1 |= 0x00000140u;

    /* 1049 frames, 0 to -0x7fee0000: one step more would pass -2^31 */
    if (!fifo_ramp(-0x1f4000, 1049) || !fifo_wait(fifo_drained))
        return false;
    fifo_fill(FULL_NEG, 4);
    udelay(2000);
    LARK_DAC_ANALOG0 |= 0x000a0000u;
    LARK_DAC_ANALOG0 |= 0x00000880u;
    LARK_DAC_ANALOG1 &= ~0x00005000u;

    /* 2098 frames, 0 to 0x7ffda000: one step more would pass 2^31 - 1 */
    if (!fifo_ramp(0xfa000, 2098) || !fifo_wait(fifo_drained))
        return false;
    fifo_fill(FULL_POS, 4);
    udelay(2000);
    /* every ANALOG1 bit set above cleared again; 0x5000 is already clear,
     * but its write is kept, as tested */
    LARK_DAC_ANALOG1 &= ~0x00000005u;
    LARK_DAC_ANALOG1 &= ~0x00005000u;
    LARK_DAC_ANALOG1 &= ~0x00000140u;
    LARK_DAC_ANALOG1 &= ~0x00000028u;
    LARK_DAC_ANALOG1 &= ~0x00400000u;
    LARK_DAC_ANALOG1 &= ~0x00800000u;
    fifo_fill(0, 4);
    udelay(2000);
    return true;
}

static void quiet_power_up(void)
{
    uint32_t fifoctl;
    bool ramped;

    /* 48 kHz for the ramps: lark_dac_set_rate(48000)'s writes, with the
     * reference brought up between the clock's and the digital path's */
    audio_pll_set(48000);
    LARK_CLK_DAC = (LARK_CLK_DAC & ~LARK_CLK_DAC_DIV_MASK) | LARK_CLK_DAC_DIV_OSR2;
    ref_power_up();
    fifoctl = LARK_DAC_FIFOCTL;
    LARK_DAC_DIGCTL = (LARK_DAC_DIGCTL & ~LARK_DAC_DIGCTL_CFG_MASK) |
                      LARK_DAC_DIGCTL_OSR2 | LARK_DAC_DIGCTL_RUN;
    /* (the levels' fade is off since lark_dac_init()) */

    /* The stage's first part. FIFO0 is clocked and fed to the digital path
     * among these writes, and left and right are disconnected. */
    LARK_DAC_ANALOG0 &= ~0x08000000u;
    LARK_DAC_ANALOG0 &= ~0x06000000u;
    LARK_CLK_DAC |= LARK_CLK_DAC_FIFO;
    LARK_DAC_DIGCTL |= LARK_DAC_DIGCTL_FIFO0;
    LARK_DAC_DIGCTL &= ~LARK_DAC_DIGCTL_FIFO1;
    LARK_DAC_ANALOG0 |= 0x00010000u;
    LARK_DAC_ANALOG0 |= 0x00000001u;
    LARK_DAC_ANALOG1 &= ~0x00030000u;
    LARK_DAC_ANALOG1 &= ~0x00040000u;
    LARK_DAC_ANALOG0 |= 0x00004000u;
    LARK_DAC_ANALOG0 |= 0x00000006u;
    LARK_DAC_ANALOG0 |= 0x00000140u;
    LARK_DAC_ANALOG0 |= 0x00001400u;
    LARK_DAC_ANALOG0 |= 0x00002200u;
    LARK_DAC_ANALOG0 |= 0x00140000u;
    LARK_DAC_ANALOG0 |= 0x00e00000u;

    /* the digital level at 0 dB for the ramps, left first */
    vol_set_0db(&LARK_DAC_VOL_L);
    vol_set_0db(&LARK_DAC_VOL_R);

    ramped = ramp_output();
    LARK_DAC_FIFOCTL = fifoctl;
    if (ramped) {
        /* one of the bits set above cleared again, muted around it */
        LARK_DAC_ANALOG0 |= LARK_DAC_A0_MUTE;
        LARK_DAC_ANALOG0 &= ~0x00400000u;
        udelay(2000);
        LARK_DAC_ANALOG0 &= ~LARK_DAC_A0_MUTE;
    }
    dev_log("dac: quiet power-up %s", ramped ? "done" : "stopped: FIFO0 stalled");

    /* Back to the driver's own state: the reference's running value and the
     * PLL at the driver's rate. The plain power-up's connected values
     * follow. */
    LARK_REF_LDO_CTL = (LARK_REF_LDO_CTL & ~REF_FIELDS) | REF_RUN;
    audio_pll_set(dac_rate);
}
#endif /* LARK_DAC_QUIET_POWER_UP */

/* Output stage power-up: the analog supply's bit 4 cleared (no sound with
 * it set), FIFO0 clocked and feeding the digital path, and the stage put
 * straight into its connected state. A cold power-up thumps (about -11 dBFS
 * peak at Line In, settling over seconds; stock's boot measures the same).
 * Connecting at power-up rather than at the first stream keeps a 3.4 kHz
 * idle tone off the output (measured). With LARK_DAC_QUIET_POWER_UP, the
 * first power-up of a boot runs the quiet one before connecting. */
void lark_dac_power_up(void)
{
    LARK_AVDDLDO_CTL &= ~LARK_AVDDLDO_BIT4;
#ifdef LARK_DAC_QUIET_POWER_UP
    if (!quiet_done) {
        quiet_done = true;
        quiet_power_up();
    }
#endif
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
