/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Lark RTC: RTC_0 (registers in lark.h). It keeps crystal time while the
 * SoC is powered and through a watchdog reset; a power-off stops it.
 *
 * The PMU's 8 Hz counter runs on through power-off, so it carries the time
 * across one. At shutdown, rtc_save_state() writes the time, the count and
 * the counter's rate (measured against the tick) to STATE_FILE. At boot, if
 * RTC_0 had stopped but the counter had not, rtc_load_state() adds the
 * counts since. The wake-up alarm is a count, armed at power-off.
 */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "rtc.h"
#include "timefuncs.h"
#include "devlog.h"
#include <time.h>
#ifdef HAVE_RTC_STATE_FILE
#include "file.h"
#include "rbpaths.h"
#endif

#define SEC_MASK    0x3f
#define MIN_SHIFT   8
#define MIN_MASK    0x3f
#define HOUR_SHIFT  16
#define HOUR_MASK   0x1f
#define DAY_MASK    0x1f
#define MONTH_SHIFT 8
#define MONTH_MASK  0x0f
#define YEAR_SHIFT  16
#define YEAR_MASK   0x7f
#define MS_MASK     0x7f
#define TM_YEAR_RTC_BASE 100        /* the year field counts from 2000 */

#define START_SETTLE_US 500

/* The counter's rate in counts per RATE_ONE seconds. Its RC oscillator is
 * a few percent off 8 Hz and moves with temperature, so each run of at
 * least CAL_MIN_TICKS measures it again. */
#define RATE_ONE        1000000
#define RATE_DEFAULT    8283000     /* this unit, room temperature */
#define RATE_MIN        7500000
#define RATE_MAX        9000000
#define CAL_MIN_TICKS   (10 * 60 * HZ)

#define STATE_FILE  ROCKBOX_DIR "/rtc.dat"
#define STATE_MAGIC 0x31435452      /* "RTC1" */

/* STATE_FILE: native order */
struct rtc_state {
    uint32_t magic;
    uint32_t time;          /* RTC_0's time, mktime() seconds... */
    uint32_t ms;            /* ...and milliseconds */
    uint32_t count;         /* the counter at that time */
    uint32_t rate;
    uint8_t alarm_hour, alarm_min, pad[2];
};

static struct {
    bool started;           /* rtc_init()'s first pass is done */
    bool time_lost;         /* RTC_0 had stopped: a power-off */
    bool count_kept;        /* the counter had not */
    bool alarm_woke;        /* the alarm started the player */
    bool alarm_on;
    int alarm_hour, alarm_min;
    uint32_t rate;
    uint32_t cal_count;     /* the rate's measurement started here */
    long cal_tick;
} rtc;

static bool rtc_running(void)
{
    return (LARK_RTC_CTL & LARK_RTC_CTL_RUN) && LARK_RTC_CLK == LARK_RTC_CLK_CFG;
}

/* It counts in the PMU's clock: read until two reads agree */
static uint32_t count_read(void)
{
    uint32_t a, b = LARK_PMU_COUNT8 & LARK_PMU_COUNT8_MASK;
    do {
        a = b;
        b = LARK_PMU_COUNT8 & LARK_PMU_COUNT8_MASK;
    } while (a != b);
    return a;
}

static uint32_t count_since(uint32_t then)
{
    uint32_t now = count_read();
    return now >= then ? now - then : now + LARK_PMU_COUNT8_PERIOD - then;
}

static uint32_t rate_now(void)
{
    long ticks = current_tick - rtc.cal_tick;
    if (ticks < CAL_MIN_TICKS)
        return rtc.rate;
    uint32_t rate = (uint64_t)count_since(rtc.cal_count) * HZ * RATE_ONE / ticks;
    return rate >= RATE_MIN && rate <= RATE_MAX ? rate : rtc.rate;
}

/* Wait for the next 8 Hz tick before reading the count to arm the alarm:
 * a write to the alarm made just after one has most of a tick to settle.
 * Returns the microseconds waited. The other bits' kind is not known, so
 * the flag is cleared by a read-modify-write, which keeps any control bit
 * (it also clears other flags; none is used). */
#define TICK8_WAIT_MAX_US 250000

static long tick8_wait(void)
{
    LARK_PMU_DET |= LARK_PMU_DET_TICK8;
    long us = 0;
    while (!(LARK_PMU_DET & LARK_PMU_DET_TICK8) && us < TICK8_WAIT_MAX_US) {
        udelay(100);
        us += 100;
    }
    return us;
}

/* Both alarm flags (lark.h): WAKE_PD bit 4 and ALARM8_FIRED, which only
 * this write clears; left set, it would outlive watchdog resets. */
static void alarm_clear_flags(void)
{
    LARK_PMU_WAKE_PD = LARK_PMU_WAKE_ALARM;
    udelay(LARK_PMU_SETTLE_US);
}

static void alarm_cancel(void)
{
    alarm_clear_flags();
    LARK_PMU_INTMASK &= ~LARK_PMU_WAKE_ALARM;
    LARK_PMU_ALARM8 &= ~LARK_PMU_COUNT8_MASK;
    udelay(LARK_PMU_SETTLE_US);
}

void rtc_init(void)
{
    if (!rtc.started) {             /* the alarm screen calls this again */
        rtc.started = true;
        dev_log("rtc: boot ALARM8 %08lx COUNT8 %08lx WAKE_PD %08lx WAKE %08lx INTMASK %08lx",
                    (unsigned long)LARK_PMU_ALARM8, (unsigned long)LARK_PMU_COUNT8,
                    (unsigned long)LARK_PMU_WAKE_PD, (unsigned long)LARK_PMU_WAKE,
                    (unsigned long)LARK_PMU_INTMASK);
        uint32_t c = LARK_PMU_COUNT8;
        rtc.count_kept = c & LARK_PMU_COUNT8_ON;
        if (!rtc.count_kept) {
            LARK_PMU_COUNT8 = c | LARK_PMU_COUNT8_ON;
            udelay(LARK_PMU_SETTLE_US);
        }
        rtc.rate = RATE_DEFAULT;
        rtc.alarm_hour = rtc.alarm_min = -1;    /* none: the screen starts at now */
        rtc.cal_count = count_read();
        rtc.cal_tick = current_tick;
        rtc.alarm_woke = LARK_PMU_WAKE_PD & LARK_PMU_WAKE_ALARM;
        alarm_cancel();
        rtc.time_lost = !rtc_running();
    }

    if (rtc_running())
        return;
    LARK_RTC_CTL = LARK_RTC_CTL_ALARM_PEND;
    LARK_RTC_CLK = 0;
    udelay(START_SETTLE_US);
    LARK_RTC_CLK = LARK_RTC_CLK_CFG;
    LARK_RTC_CTL |= LARK_RTC_CTL_INIT;
    LARK_RTC_CTL |= LARK_RTC_CTL_RUN;
}

/* The fields don't latch: read again if a second passed in between */
static unsigned int read_time(struct tm *tm)
{
    uint32_t ymd, dhms, ms;
    do {
        ymd = LARK_RTC_YMD;
        dhms = LARK_RTC_DHMS;
        ms = LARK_RTC_MS & MS_MASK;
    } while (dhms != LARK_RTC_DHMS || ymd != LARK_RTC_YMD);

    tm->tm_sec = dhms & SEC_MASK;
    tm->tm_min = (dhms >> MIN_SHIFT) & MIN_MASK;
    tm->tm_hour = (dhms >> HOUR_SHIFT) & HOUR_MASK;
    tm->tm_mday = ymd & DAY_MASK;
    tm->tm_mon = ((ymd >> MONTH_SHIFT) & MONTH_MASK) - 1;
    tm->tm_year = ((ymd >> YEAR_SHIFT) & YEAR_MASK) + TM_YEAR_RTC_BASE;
    return ms * 10;
}

static void write_time(const struct tm *tm, unsigned int ms)
{
    LARK_RTC_CTL &= ~LARK_RTC_CTL_RUN;
    LARK_RTC_YMD = (uint32_t)(tm->tm_year - TM_YEAR_RTC_BASE) << YEAR_SHIFT |
                   (uint32_t)(tm->tm_mon + 1) << MONTH_SHIFT | tm->tm_mday;
    LARK_RTC_DHMS = (uint32_t)tm->tm_hour << HOUR_SHIFT |
                    (uint32_t)tm->tm_min << MIN_SHIFT | tm->tm_sec;
    LARK_RTC_MS = ms / 10;
    LARK_RTC_CTL |= LARK_RTC_CTL_RUN;
}

int rtc_read_datetime(struct tm *tm)
{
    read_time(tm);
    set_day_of_week(tm);
    set_day_of_year(tm);
    return 1;
}

int rtc_write_datetime(const struct tm *tm)
{
    write_time(tm, 0);
    return 1;
}

#ifdef HAVE_RTC_STATE_FILE
void rtc_save_state(void)
{
    struct tm tm;
    struct rtc_state s = {
        .magic = STATE_MAGIC,
        .rate = rate_now(),
        .alarm_hour = rtc.alarm_hour,
        .alarm_min = rtc.alarm_min,
    };
    int old = disable_irq_save();
    s.ms = read_time(&tm);
    s.count = count_read();
    restore_irq(old);
    s.time = mktime(&tm);

    int fd = open(STATE_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        write(fd, &s, sizeof(s));
        close(fd);
    }
    dev_log("rtc: saved %lu.%03lu s at count %lu, rate %lu", (unsigned long)s.time,
                (unsigned long)s.ms, (unsigned long)s.count, (unsigned long)s.rate);
}

/* A counter that was off at boot was reset with the PMU (a flat battery):
 * its count says nothing. Off for longer than its period (~94 days) the
 * time comes out short by whole periods. */
void rtc_load_state(void)
{
    struct rtc_state s;
    int fd = open(STATE_FILE, O_RDONLY);
    if (fd < 0)
        return;
    bool ok = read(fd, &s, sizeof(s)) == sizeof(s) && s.magic == STATE_MAGIC;
    close(fd);
    dev_log("rtc: state %d; RTC lost %d, counter kept %d, alarm woke %d; alarm %d:%02d",
                ok, rtc.time_lost, rtc.count_kept, rtc.alarm_woke,
                ok ? (int8_t)s.alarm_hour : -1, ok ? (int8_t)s.alarm_min : -1);
    if (!ok)
        return;

    rtc.alarm_hour = s.alarm_hour;
    rtc.alarm_min = s.alarm_min;
    if (s.rate >= RATE_MIN && s.rate <= RATE_MAX)
        rtc.rate = s.rate;
    if (!rtc.time_lost || !rtc.count_kept)
        return;

    int old = disable_irq_save();
    uint64_t ms = s.ms + (uint64_t)count_since(s.count) * 1000 * RATE_ONE / rtc.rate;
    time_t t = s.time + ms / 1000;
    struct tm tm;
    gmtime_r(&t, &tm);
    write_time(&tm, ms % 1000);
    restore_irq(old);
    rtc.time_lost = false;
    dev_log("rtc: restored %lu s later at rate %lu", (unsigned long)(t - s.time),
                (unsigned long)rtc.rate);
}
#endif /* HAVE_RTC_STATE_FILE */

/* The alarm is armed for its next hour:minute when enabled and again at
 * power-off, with the rate measured by then. It wakes the player from
 * power-off; one that comes while the player is on is only reported. */
#ifdef HAVE_RTC_ALARM
static void alarm_arm(void)
{
    struct tm tm;
    read_time(&tm);
    long secs = (rtc.alarm_hour * 60 + rtc.alarm_min) * 60L -
                ((tm.tm_hour * 60 + tm.tm_min) * 60L + tm.tm_sec);
    if (secs <= 0)
        secs += 24 * 3600;
    uint32_t n = (uint64_t)secs * rate_now() / RATE_ONE;

    alarm_clear_flags();
    long us = tick8_wait();
    uint32_t a = count_read() + n;
    if (a > LARK_PMU_COUNT8_MASK)
        a -= LARK_PMU_COUNT8_PERIOD;
    LARK_PMU_ALARM8 = (LARK_PMU_ALARM8 & ~LARK_PMU_COUNT8_MASK) | a;
    LARK_PMU_WAKE |= LARK_PMU_WAKE_ALARM;
    LARK_PMU_INTMASK |= LARK_PMU_WAKE_ALARM;
    udelay(LARK_PMU_SETTLE_US);
    dev_log("rtc: alarm in %ld s at count %lu (tick after %ld us); ALARM8 %08lx",
                secs, (unsigned long)a, us, (unsigned long)LARK_PMU_ALARM8);
}

void rtc_set_alarm(int h, int m)
{
    rtc.alarm_hour = h;
    rtc.alarm_min = m;
}

void rtc_get_alarm(int *h, int *m)
{
    *h = rtc.alarm_hour;
    *m = rtc.alarm_min;
}

void rtc_enable_alarm(bool enable)
{
    rtc.alarm_on = enable;
    if (enable)
        alarm_arm();
    else
        alarm_cancel();
}

bool rtc_check_alarm_started(bool release_alarm)
{
    bool woke = rtc.alarm_woke;
    if (release_alarm)
        rtc.alarm_woke = false;
    return woke;
}

bool rtc_check_alarm_flag(void)
{
    uint32_t a8 = LARK_PMU_ALARM8;
    if (!(a8 & LARK_PMU_ALARM8_FIRED))
        return false;
    alarm_clear_flags();
    dev_log("rtc: alarm while on; ALARM8 %08lx, now %08lx COUNT8 %08lx",
                (unsigned long)a8, (unsigned long)LARK_PMU_ALARM8,
                (unsigned long)LARK_PMU_COUNT8);
    return true;
}
#endif /* HAVE_RTC_ALARM */

/* Armed again with the rate measured by now, then a tick of the PMU's clock
 * passes before the power-off command */
void lark_rtc_poweroff(void)
{
#ifdef HAVE_RTC_ALARM
    if (rtc.alarm_on) {
        alarm_arm();
        tick8_wait();
    }
#endif
}
