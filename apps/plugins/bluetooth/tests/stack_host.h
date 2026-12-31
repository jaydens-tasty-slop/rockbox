/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Included before all else in what stranger_test is made of: the kernel for
 * hci.c, l2cap.c and hid.c on a PC, where one thread does everything */
#ifndef STACK_HOST_H
#define STACK_HOST_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

#define __SYSTEM_H__
#define STRING_EXTRA_H
#define LOGF_H
#define KERNEL_H
#define _BUTTON_H_
#define logf(...) do { } while (0)
#define HZ 100
#define MODEL_NAME "Rockbox"
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define ALIGN_UP(x, n) (((x) + (n) - 1) / (n) * (n))
#define TIME_BEFORE(a, b) ((long)((a) - (b)) < 0)
#define TIME_AFTER(a, b) TIME_BEFORE(b, a)
#define OBJ_WAIT_TIMEDOUT -1

enum
{
    BUTTON_PAD_UP = 1, BUTTON_PAD_DOWN = 2, BUTTON_PAD_LEFT = 4,
    BUTTON_PAD_RIGHT = 8, BUTTON_PAD_A = 0x10, BUTTON_PAD_B = 0x20,
    BUTTON_PAD_X = 0x40, BUTTON_PAD_Y = 0x80, BUTTON_PAD_L1 = 0x100,
    BUTTON_PAD_R1 = 0x200, BUTTON_PAD_L2 = 0x400, BUTTON_PAD_R2 = 0x800,
    BUTTON_PAD_MENU = 0x1000, BUTTON_PAD_VIEW = 0x2000,
    BUTTON_PAD_HOME = 0x4000
};
enum { SYS_BT_AUDIO_CONNECTED = 1, SYS_BT_AUDIO_DISCONNECTED };
bool button_queue_empty(void);
void button_queue_post(long id, intptr_t data);

struct event_queue { int unused; };
struct semaphore { int unused; };
extern long current_tick;
void queue_post(struct event_queue *queue, long id, intptr_t data);
int semaphore_wait(struct semaphore *s, int timeout);
void semaphore_release(struct semaphore *s);
void sleep_ticks(int ticks);
#define sleep(ticks) sleep_ticks(ticks)
static inline int disable_irq_save(void) { return 0; }
static inline void restore_irq(int level) { (void)level; }
size_t strlcpy(char *to, const char *from, size_t size);
#endif
