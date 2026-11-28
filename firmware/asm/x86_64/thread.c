/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox Project
 *
 * x86-64 threading support
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

/*---------------------------------------------------------------------------
 * Start the thread running and terminate it if it returns
 *---------------------------------------------------------------------------
 */

void start_thread(void) USED_ATTR; /* Provide C access to ASM label */
static void USED_ATTR _start_thread(void)
{
    /* rax = context */
    asm volatile (
      "start_thread:                \n"
        "movq   48(%rax), %rsp      \n" /* Set initial sp */
        "andq   $-16, %rsp          \n" /* ABI requires 16-byte alignment */
        "movq   $0, 56(%rax)        \n" /* Clear start address */
        "callq  *8(%rax)            \n" /* Start the thread (fn in rbp slot) */
    );
    thread_exit();
}

/* Place the function pointer in the rbp slot and the start_thread pointer
 * in context.start */
#define THREAD_STARTUP_INIT(core, thread, function)            \
    ({ (thread)->context.r[1]  = (uint64_t)(function),         \
       (thread)->context.start = (uint64_t)start_thread; })

/*---------------------------------------------------------------------------
 * Store non-volatile context.
 *
 * As on the other ports, this and load_context() are inlined into
 * switch_thread(), so the stack pointer saved here points into that
 * function's frame; switching to another thread resumes it at the end of
 * its own call to switch_thread().
 *---------------------------------------------------------------------------
 */
static inline void store_context(void* addr)
{
    asm volatile (
        "movq  %%rbx,  0(%0)    \n"
        "movq  %%rbp,  8(%0)    \n"
        "movq  %%r12, 16(%0)    \n"
        "movq  %%r13, 24(%0)    \n"
        "movq  %%r14, 32(%0)    \n"
        "movq  %%r15, 40(%0)    \n"
        "movq  %%rsp, 48(%0)    \n"
        : : "r" (addr) : "memory"
    );
}

/*---------------------------------------------------------------------------
 * Load non-volatile context.
 *---------------------------------------------------------------------------
 */
static inline void load_context(const void* addr)
{
    asm volatile (
        "movq  %0, %%rax        \n"
        "movq  56(%%rax), %%rcx \n" /* Get start address */
        "testq %%rcx, %%rcx     \n"
        "jz    1f               \n" /* NULL -> already running */
        "jmpq  *%%rcx           \n" /* rax = context */
    "1:                         \n"
        "movq   0(%%rax), %%rbx \n"
        "movq   8(%%rax), %%rbp \n"
        "movq  16(%%rax), %%r12 \n"
        "movq  24(%%rax), %%r13 \n"
        "movq  32(%%rax), %%r14 \n"
        "movq  40(%%rax), %%r15 \n"
        "movq  48(%%rax), %%rsp \n"
        : : "r" (addr)
        : "rax", "rcx", "rbx", "r12", "r13", "r14", "r15", "memory"
    );
}
