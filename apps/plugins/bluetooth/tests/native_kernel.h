/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What firmware/player-link-bt.c needs of Rockbox, for the tests on a PC */
#ifndef NATIVE_KERNEL_H
#define NATIVE_KERNEL_H

#include <pthread.h>
#include <stdlib.h>

#define SHAREDBSS_ATTR
#define MIN(a, b) ((a) < (b) ? (a) : (b))

struct mutex { pthread_mutex_t mutex; };
#define mutex_init(m)   pthread_mutex_init(&(m)->mutex, NULL)
#define mutex_lock(m)   pthread_mutex_lock(&(m)->mutex)
#define mutex_unlock(m) pthread_mutex_unlock(&(m)->mutex)

/* One block at a time */
static void *native_block;
static inline int core_alloc_top(size_t size)
{
    native_block = malloc(size);
    return native_block ? 1 : 0;
}
static inline void core_pin(int handle) { (void)handle; }
static inline void *core_get_data(int handle)
{
    (void)handle;
    return native_block;
}
static inline void core_free(int handle)
{
    (void)handle;
    free(native_block);
    native_block = NULL;
}

#endif /* NATIVE_KERNEL_H */
