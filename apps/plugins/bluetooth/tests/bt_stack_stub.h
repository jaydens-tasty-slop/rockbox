/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a test on a PC needs before firmware/bluetooth/bt.h and link.c: the
 * kernel's types, in place of the headers that have them on a player */
#ifndef BT_STACK_STUB_H
#define BT_STACK_STUB_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "native_kernel.h"

#define __SYSTEM_H__
#define STRING_EXTRA_H
#define LOGF_H
#define logf(...) do { } while (0)
#define KERNEL_H

#define HZ 100
#define MAX(a, b) ((a) > (b) ? (a) : (b))

struct event_queue { int unused; };
struct semaphore { int unused; };
void queue_post(struct event_queue *queue, long id, intptr_t data);
void semaphore_init(struct semaphore *s, int max, int start);
int semaphore_wait(struct semaphore *s, int timeout);
#endif
