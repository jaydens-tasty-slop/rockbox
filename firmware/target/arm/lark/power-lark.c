/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Power through the Lark SoC's PMU: the battery reading, power-off and
 * wake. The cell's own tables are the board's
 * (tengsen/BOARD/powermgmt-BOARD.c). */
#include "config.h"
#include "system.h"
#include "cpu.h"
#include "power.h"
#include "powermgmt.h"
#include "adc.h"
#include "devlog.h"
#include "boot-lark.h"

/* The battery ADC's per-unit offset in raw units, from the eFuse */
static int battery_offset;

static void read_battery_offset(void)
{
    uint32_t word = lark_efuse_word(LARK_EFUSE_BAT_WORD);
    int field = (word >> LARK_EFUSE_BAT_SHIFT) & ((1 << LARK_EFUSE_BAT_BITS) - 1);
    int sign = 1 << (LARK_EFUSE_BAT_BITS - 1);
    battery_offset = ((field ^ sign) - sign) * LARK_EFUSE_BAT_UNIT;
}

/* Charging. On the Tengsen boards a charger of the board's own charges the
 * cell whenever DC5V is in: the SoC charger's switch and current level
 * change nothing in the cell's rise (Lark facts L-F-0047, L-F-0048). So
 * nothing here can stop, limit or time a charge, or tell whether it has
 * ended. The SoC charger stays stopped. */
static bool power_present(void)
{
    return LARK_PMU_DET & LARK_PMU_DET_DC5V;
}

void power_init(void)
{
#ifdef LARK_RECOVERY_WATCHDOG
    lark_heartbeat_start();
#endif
    read_battery_offset();
    dev_log("battery ADC offset %d raw", battery_offset);
    LARK_CHG_CTL |= LARK_CHG_STOP;
}

unsigned int power_input_status(void)
{
    return power_present() ? POWER_INPUT_USB_CHARGER : POWER_INPUT_NONE;
}

/* With DC5V in, the board's charger is charging or has finished: no
 * register tells which */
bool charging_state(void)
{
    return power_present();
}

/* The boot ROM leaves the PMU ADC sampling the battery and the key ladder;
 * make sure of both. Nothing goes through adc_read(). */
void adc_init(void)
{
    LARK_PMUADC_CTL |= (1u << LARK_PMUADC_BAT) | (1u << LARK_PMUADC_KEYS) |
                       LARK_PMUADC_RUN;
}

/* The PMU cuts the supply; the on/off key (or plugging DC5V in) wakes the
 * player into a normal boot. The board's charger carries on while DC5V is
 * in. The key that asked for the power-off is let go first, as a held key
 * would wake it. */
#define RELEASE_WAIT_MS 10000

static uint32_t wake_sources(void)
{
    return LARK_PMU_WAKE_BASE | (power_present() ? 0 : LARK_PMU_WAKE_DC5V);
}

void power_off(void)
{
#ifdef LARK_DEV
    dev_poweroff_check();
#endif
    int ms = 0;
    while (ms < RELEASE_WAIT_MS && (LARK_PMU_KEY & LARK_PMU_KEY_ONOFF)) {
        udelay(1000);
        ms++;
    }
    dev_log("power: off, key up after %d ms", ms);
#ifdef LARK_FAILSAFE
    lark_failsafe_clear();
#endif
    lark_rtc_poweroff();
    udelay(10000);
    LARK_PMU_WAKE = wake_sources();
    udelay(500);
    disable_irq();
    LARK_PMU_OFF = 0;
    udelay(10000);
    dev_log("power: still on after the off command");
    system_reboot();
}

#ifdef LARK_FAILSAFE
/* At least US microseconds at any clock up to CPUFREQ_MAX, without
 * udelay(): before data exists FREQ has no value and SysTick is off.
 * A round takes a cycle at the very least. */
static void cut_wait(uint32_t us)
{
    for (volatile uint32_t n = us * (CPUFREQ_MAX / 1000000); n; n--)
        ;
}

/* power_off()'s end without the kernel: for the failsafe's boot and a
 * panic (system-lark.c). No alarm is armed beyond what is set already. */
void lark_power_cut(void)
{
    LARK_PMU_WAKE = wake_sources();
    cut_wait(500);
    disable_irq();
    LARK_PMU_OFF = 0;
    cut_wait(10000);
}
#endif

/* The PMU's ADC samples the battery continuously. Clearing the pending
 * flag and waiting for it again gives a fresh sample, scaled to its full
 * scale after the per-unit offset (within -75..+70 mV). */
int _battery_voltage(void)
{
    const uint32_t pend = 1u << LARK_PMUADC_BAT;
    LARK_PMUADC_PEND = pend;
    for (int i = 0; i < 200 && !(LARK_PMUADC_PEND & pend); i++)
        udelay(10);
    int raw = (int)(LARK_PMUADC_DATA(LARK_PMUADC_BAT) & LARK_PMUADC_MASK) +
              battery_offset;
    return raw > 0 ? raw * LARK_PMUADC_BAT_MV >> LARK_PMUADC_BITS : 0;
}
