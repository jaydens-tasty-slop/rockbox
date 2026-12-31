/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Development builds' log ring, serial mirror, key scripts and thread traces,
 * shared by the targets that define HAVE_DEVLOG (devlog.h). */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "vuprintf.h"
#include "devlog.h"
#include "kernel/thread-internal.h"
#ifdef USB_ENABLE_SERIAL
#include "usbstack/usb_serial.h"
#endif
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define LOG_LINE_BYTES 256      /* longest log line ("ticks" ~226) */

static volatile int held_buttons;   /* a key script's press (dev_keys)... */
static volatile long held_until;    /* ...until this tick */
#ifdef HAVE_TOUCHSCREEN
#define HELD_POINTS 4
static volatile bool held_touch;    /* ...or its touch, from held_pos[0..1] at */
static volatile long held_from;     /* this tick through each held_pos[] point */
static volatile int held_pos[2 * HELD_POINTS];  /* in turn, to the last at */
static volatile int held_points;                /* held_until */
#if defined(TOUCHSCREEN_POINTS) && TOUCHSCREEN_POINTS > 1
static volatile bool held_second;   /* and a second finger, still, at */
static volatile int held_pos2[2];   /* this point (touchscreen_read_points()) */
#endif
#endif
bool dev_usb_enabled;
bool dev_poweroff_dry;
struct dev_sd_stats dev_sd_stats;

void dev_poweroff_check(void)
{
    if (!dev_poweroff_dry)
        return;
    dev_log("power_off() (dry run): back to the host");
    dev_return_now();
}

static uint32_t *ring_head;
static char *ring_data;
static uint32_t ring_size;

void devlog_init(uint32_t *head, char *data, uint32_t size)
{
    ring_head = head;
    ring_data = data;
    ring_size = size;
}

/* n ring bytes from total offset pos */
static void ring_get(uint32_t pos, char *out, size_t n)
{
    while (n) {
        size_t at = pos % ring_size, k = MIN(n, ring_size - at);
        memcpy(out, &ring_data[at], k);
        pos += k;
        out += k;
        n -= k;
    }
}

/* n bytes into the ring at its head; interrupts masked */
static void ring_put(const char *s, size_t n)
{
    while (n) {
        size_t at = *ring_head % ring_size, k = MIN(n, ring_size - at);
        memcpy(&ring_data[at], s, k);
        *ring_head += k;
        s += k;
        n -= k;
    }
}

uint32_t dev_log_head(void)
{
    return ring_head ? *ring_head : 0;
}

size_t dev_log_read(uint32_t *pos, char *out, size_t size)
{
    if (!ring_head)
        return 0;
    int old = disable_irq_save();
    uint32_t head = *ring_head;
    if (head - *pos > ring_size)
        *pos = head - ring_size;        /* older bytes were overwritten */
    size_t n = MIN(head - *pos, size);
    ring_get(*pos, out, n);
    *pos += n;
    restore_irq(old);
    return n;
}

static int raw_push(void *userp, int c)
{
    (void)userp;
    ring_data[(*ring_head)++ % ring_size] = (char)c;
    return 1;
}

void dev_log_raw(const char *fmt, ...)
{
    if (!ring_head)
        return;
    va_list ap;
    va_start(ap, fmt);
    vuprintf(raw_push, NULL, fmt, ap);
    va_end(ap);
}

#ifdef USB_ENABLE_SERIAL
/* Serial output in chunks of at most one full-speed bulk packet (64 B);
 * the shell's thread waits up to 20 x 10 ms per chunk for room, 2 s for a
 * reply's end */
#define SERIAL_CHUNK      64
#define SERIAL_WAIT_TRIES 20
#define SERIAL_END_TRIES  200
#define SERIAL_LINE_BYTES 200   /* longest mirrored log line */

static bool serial_owner_set;
static unsigned int serial_owner;

void dev_serial_owner(unsigned int thread)
{
    serial_owner = thread;
    serial_owner_set = true;
}

/* Nothing goes out until the host has written since the port was last
 * configured: each enumeration gives a new ttyACM with ECHO on, and lines
 * queued before the host set it raw came back as a command (the shell's
 * "err bt:" in place of the reply). */
static bool serial_heard;
/* TODO(cleanup): lost shell replies. A configuration mid-session (no new
 * ttyACM on the host) would leave the shell silent until the host writes */
static unsigned serial_connections;
static long serial_connected_tick;

void dev_serial_heard(void)
{
    serial_heard = true;
}

void dev_serial_connected(void)
{
    serial_heard = false;
    serial_connections++;
    serial_connected_tick = current_tick;
}

static bool serial_mid_line;        /* the last byte queued was no newline */
/* TODO(cleanup): lost shell replies. */
static unsigned serial_reply_drops; /* shell output dropped after waiting */
static long serial_drop_tick;
static unsigned serial_end_newlines;/* reply ends that needed a newline */

/* Queue data for the shell, waiting (up to tries x 10 ms per chunk) for
 * room in the 512 B send buffer instead of dropping it. */
static void serial_send(const char *data, size_t length, int wait_tries)
{
    if (!serial_heard)
        return;
    /* Only the shell's thread waits: a log line from another (the
       Bluetooth stack's, with "bt hci trace on") stalled it 0.4 s a
       line; the ring keeps what the mirror drops. Interrupts never wait
       (the shell's "err busy" comes from the USB interrupt). */
    bool can_wait = get_interrupt_number() == 0 && irq_enabled() &&
                    serial_owner_set && thread_self() == serial_owner;
    /* The others' lines go whole or not at all: one cut after a chunk
       left the stream mid-line, and the shell's "ok" after it was no
       line of its own (the host waited out a reply it had). */
    if (!can_wait && usb_serial_send_space() < (int)length)
        return;
    while (length && usb_serial_send_space() >= 0) {
        size_t n = MIN(length, SERIAL_CHUNK);
        for (int tries = 0; can_wait && usb_serial_send_space() < (int)n &&
                            tries < wait_tries; tries++)
            sleep(HZ / 100 ? HZ / 100 : 1);
        if (usb_serial_send_space() < (int)n) {
            if (can_wait) {
                serial_reply_drops++;
                serial_drop_tick = current_tick;
            }
            return;     /* host not reading */
        }
        usb_serial_send((const unsigned char *)data, (int)n);
        serial_mid_line = data[n - 1] != '\n';
        data += n;
        length -= n;
    }
}

void dev_serial_write(const char *data, size_t length)
{
    serial_send(data, length, SERIAL_WAIT_TRIES);
}

void dev_serial_end(const char *data, size_t length)
{
    if (serial_mid_line) {
        serial_end_newlines++;
        serial_send("\n", 1, SERIAL_END_TRIES);
    }
    serial_send(data, length, SERIAL_END_TRIES);
}

void dev_serial_state(char *buf, size_t size)
{
    int queued, in_transit;
    unsigned refused;
    usb_serial_dev_state(&queued, &in_transit, &refused);
    snprintf(buf, size, "serial %d B queued, %d in transit, %u refused, "
             "%u reply drops (last tick %ld), %u end newlines, "
             "%u connections (last tick %ld)", queued, in_transit, refused,
             serial_reply_drops, serial_drop_tick, serial_end_newlines,
             serial_connections, serial_connected_tick);
}
#endif /* USB_ENABLE_SERIAL */

/* Formatted with interrupts on, then copied into the ring masked: masked
 * formatting took milliseconds a line on the YP3 (vuprintf from XIP), and
 * its Bluetooth interrupt must run every 1.25 ms or a packet is lost. */
void dev_log(const char *fmt, ...)
{
    char line[LOG_LINE_BYTES];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof line - 1, fmt, ap);
    va_end(ap);
    if (n < 0)
        n = 0;
    if (n > (int)sizeof line - 2)
        n = sizeof line - 2;
    line[n] = '\n';
    if (ring_head) {
        int old = disable_irq_save();
        ring_put(line, n + 1);
        restore_irq(old);
    }
#ifdef USB_ENABLE_SERIAL
    /* usb_serial_send() is for threads only */
    if (get_interrupt_number() == 0) {
        if (n > SERIAL_LINE_BYTES - 2) {
            n = SERIAL_LINE_BYTES - 2;
            line[n] = '\n';
        }
        serial_send(line, n + 1, SERIAL_WAIT_TRIES);
    }
#endif
}

void dev_log_returns(const char *prefix, const uint32_t *sp,
                     const uint32_t *end, int max)
{
    char line[LOG_LINE_BYTES - 8];
    int len = snprintf(line, sizeof line, "%s:", prefix);
    for (int n = 0; sp < end && n < max && len < (int)sizeof line - 10; sp++)
        if ((*sp & 1) && dev_code_address(*sp & ~1u)) {
            len += snprintf(line + len, sizeof line - len, " %08lx",
                            (unsigned long)(*sp & ~1u));
            n++;
        }
    dev_log("%s", line);
}

#define TRACE_RETURNS 12        /* return addresses logged per thread */

static void thread_trace(const struct thread_entry *t)
{
    const uint32_t *sp = (const uint32_t *)t->context.sp;
    const uint32_t *stack = (const uint32_t *)t->stack;
    const uint32_t *end = (const uint32_t *)((char *)t->stack + t->stack_size);
    /* its stack's high-water mark: the fill (DEADBEEF) no call reached */
    const uint32_t *used = stack;
    while (used < end && *used == DEADBEEF)
        used++;
    char prefix[96];
    snprintf(prefix, sizeof prefix, "thread %s: state %d lr %08lx sp %08lx, stack %u of %u",
             t->name ? t->name : "?", (int)t->state,
             (unsigned long)t->context.lr, (unsigned long)(uintptr_t)sp,
             (unsigned)((end - used) * 4), (unsigned)t->stack_size);
    /* the running thread's saved sp is stale; a wild one is no stack */
    if (t == __running_self_entry() || sp < stack || sp >= end)
        sp = end;
    dev_log_returns(prefix, sp, end, TRACE_RETURNS);
}

void dev_thread_trace(unsigned int thread_id)
{
    thread_trace(__thread_id_entry(thread_id));
}

void dev_thread_trace_waiter(unsigned int thread_id)
{
    const struct thread_entry *t = __thread_id_entry(thread_id);
    if (t->state == STATE_BLOCKED)
        dev_thread_trace_all();
    else
        thread_trace(t);
}

void dev_thread_trace_name(const char *name)
{
    for (unsigned int i = 0; i < MAXTHREADS; i++) {
        const struct thread_entry *t = __thread_slot_entry(i);
        if (t->state != STATE_KILLED && t->name && !strcmp(t->name, name)) {
            thread_trace(t);
            return;
        }
    }
}

void dev_thread_trace_all(void)
{
    for (unsigned int i = 0; i < MAXTHREADS; i++) {
        const struct thread_entry *t = __thread_slot_entry(i);
        if (t->state != STATE_KILLED)
            thread_trace(t);
    }
}

bool devlog_config_find(const char *text, size_t size, const char *key,
                        char *buf, size_t bufsize)
{
    const char *p = text, *end = text + size;
    size_t klen = strlen(key);
    while (p < end && *p != '\0' && *p != (char)0xff) {
        const char *eol = memchr(p, '\n', end - p);
        if (!eol)
            eol = end;
        if ((size_t)(eol - p) > klen && p[klen] == '=' && !memcmp(p, key, klen)) {
            size_t n = MIN((size_t)(eol - (p + klen + 1)), bufsize - 1);
            memcpy(buf, p + klen + 1, n);
            buf[n] = '\0';
            return true;
        }
        p = eol + 1;
    }
    return false;
}

/* The letters of the keys the target has (arb's key_letters): the ring,
 * S its centre (or, without one, play), B back, M menu, the volume keys and
 * the on/off key */
static const struct { char letter; int button; } key_letters[] = {
#ifdef BUTTON_UP
    { 'U', BUTTON_UP }, { 'D', BUTTON_DOWN }, { 'L', BUTTON_LEFT },
    { 'R', BUTTON_RIGHT },
#elif defined(HAVE_GAMEPAD_GAMES)
    /* a gamepad's: d-pad, A, B, Options and PS */
    { 'U', BUTTON_PAD_UP }, { 'D', BUTTON_PAD_DOWN }, { 'L', BUTTON_PAD_LEFT },
    { 'R', BUTTON_PAD_RIGHT }, { 'A', BUTTON_PAD_A }, { 'b', BUTTON_PAD_B },
    { 'O', BUTTON_PAD_MENU }, { 'H', BUTTON_PAD_HOME },
#endif
#if defined(BUTTON_SELECT)
    { 'S', BUTTON_SELECT },
#elif defined(BUTTON_PLAY)
    { 'S', BUTTON_PLAY },
#endif
#ifdef BUTTON_BACK
    { 'B', BUTTON_BACK },
#endif
#ifdef BUTTON_MENU
    { 'M', BUTTON_MENU },
#endif
#ifdef BUTTON_VOL_UP
    { 'V', BUTTON_VOL_UP }, { 'v', BUTTON_VOL_DOWN },
#endif
#ifdef BUTTON_POWER
    { 'P', BUTTON_POWER },
#endif
};

static int key_button(char c)
{
    for (size_t i = 0; i < ARRAYLEN(key_letters); i++)
        if (key_letters[i].letter == c)
            return key_letters[i].button;
    return 0;
}

int dev_held_buttons(void)
{
    return TIME_BEFORE(current_tick, held_until) ? held_buttons : 0;
}

#ifdef HAVE_TOUCHSCREEN
bool dev_held_touch(int *x, int *y)
{
    long now = current_tick, from = held_from, until = held_until;
    if (!held_touch || !TIME_BEFORE(now, until))
        return false;
    /* the first report the driver takes (a tick after the script's) is the
     * start point, as a finger's first report is where it came down */
    long span = MAX(until - from - 2, 1), t = MAX(0, MIN(now - from - 1, span));
    int legs = MAX(held_points - 1, 1);
    long u = t * legs;
    int i = MIN(u / span, legs - 1);
    long f = u - i * span;
    const volatile int *a = &held_pos[2 * i], *b = held_points > 1 ? a + 2 : a;
    *x = a[0] + (b[0] - a[0]) * f / span;
    *y = a[1] + (b[1] - a[1]) * f / span;
    return true;
}

#if defined(TOUCHSCREEN_POINTS) && TOUCHSCREEN_POINTS > 1
bool dev_held_touch2(int *x, int *y)
{
    if (!held_touch || !held_second || !TIME_BEFORE(current_tick, held_until))
        return false;
    *x = held_pos2[0];
    *y = held_pos2[1];
    return true;
}
#endif
#endif

static const char *parse_number(const char *s, long *n)
{
    for (*n = 0; isdigit((unsigned char)*s); s++)
        *n = *n * 10 + *s - '0';
    return s;
}

#ifdef HAVE_TOUCHSCREEN
/* "X:Y" at S into POS; its end, or NULL */
static const char *parse_point(const char *s, int pos[2])
{
    long x, y;
    const char *e = parse_number(s, &x);
    if (e == s || *e != ':')
        return NULL;
    const char *f = parse_number(e + 1, &y);
    if (f == e + 1)
        return NULL;
    pos[0] = x;
    pos[1] = y;
    return f;
}
#endif

void dev_keys(const char *script)
{
    const char *p = script;
    for (;;) {
        while (*p == ' ' || *p == ',')
            p++;
        if (!*p)
            return;
        const char *c = p;
        int buttons = 0;
        bool touch = false;
#ifdef HAVE_TOUCHSCREEN
        int pos[2 * HELD_POINTS], points = 1;
#if defined(TOUCHSCREEN_POINTS) && TOUCHSCREEN_POINTS > 1
        int pos2[2];
        bool second = false;
#endif
        if (*c == '@') {
            /* a tap, or a stroke through up to HELD_POINTS points in
             * turn, each leg an equal share of its time */
            c = parse_point(c + 1, &pos[0]);
            while (c && *c == '>' && points < HELD_POINTS)
                c = parse_point(c + 1, &pos[2 * points++]);
#if defined(TOUCHSCREEN_POINTS) && TOUCHSCREEN_POINTS > 1
            /* "&X2:Y2": a second finger down at X2:Y2 all along */
            if (c && *c == '&') {
                c = parse_point(c + 1, pos2);
                second = true;
            }
#endif
            touch = c != NULL;
            if (!c)
                c = p;          /* reported below */
        }
#endif
        if (!touch)
            for (int b; (b = key_button(*c)); c++)
                buttons |= b;
        long ticks = 0;
        if (buttons || touch) {
            ticks = HZ * 15 / 100;
            if (*c == '+')
                for (ticks = 0; *c == '+'; c++)
                    ticks += HZ;
            else if (*c == '*')
                ticks = HZ * 6 / 5, c++;
            else if (*c == '~')
                ticks = HZ / 8, c++;
        } else {
            long ms;
            c = parse_number(c, &ms);
            ticks = ms * HZ / 1000;
        }
        if (c == p || (*c && *c != ' ' && *c != ',')) {
            dev_log("keys: bad token at '%s'", p);
            return;
        }
        if (buttons || touch) {
            long now = current_tick;
#ifdef HAVE_TOUCHSCREEN
            if (touch) {
                for (int i = 0; i < 2 * points; i++)
                    held_pos[i] = pos[i];
                held_points = points;
                held_from = now;
#if defined(TOUCHSCREEN_POINTS) && TOUCHSCREEN_POINTS > 1
                held_pos2[0] = second ? pos2[0] : 0;
                held_pos2[1] = second ? pos2[1] : 0;
                held_second = second;
#endif
            }
            held_touch = touch;
#endif
            held_buttons = buttons;
            held_until = now + ticks;
            sleep(ticks);
            held_buttons = 0;
            ticks = HZ / 5;
        }
        sleep(MAX(ticks, 1));
        p = c;
    }
}
