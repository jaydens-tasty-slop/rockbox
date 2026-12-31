/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The inner loops that make a picture, run from RAM.
 *
 * Decoding and scaling rows takes most of the time, and core code runs from
 * uncached flash. So these functions are copied into the memory of the
 * decode, as far as that has room, and run there: first jpeg_load.c's own,
 * the ROW_CODE ones, then resize.c's, the SCALER_CODE ones. Within a file
 * they call each other relative to themselves, and what is outside through
 * FAR(); apps.make checks that. */
#ifndef _ROW_CODE_H_
#define _ROW_CODE_H_

#include "resize.h"

/* Not on the Lark, whose flash has a 32 KB cache */
#if defined(HAVE_ALBUMART_CACHE) && !defined(PLUGIN) && defined(CPU_ARM) && \
    CONFIG_CPU != LARK
#define ROW_CODE_COPY
#define ROW_CODE_ALIGN 8
#define ROW_CODE __attribute__((section(".text.row_code")))
#define SCALER_CODE __attribute__((section(".text.scaler_code")))
#define FAR(fn) \
({ \
    typeof(&(fn)) far__ = (fn); \
    asm ("" : "+r" (far__)); /* no direct call */ \
    far__; \
})
/* A SCALER_CODE function's copy, or itself if there is none */
#define SCALER_COPY(fn, ctx) \
    ((typeof(&(fn)))((intptr_t)&(fn) + (ctx)->code_moved))

/* linker script */
extern const char __row_code_begin[], __scaler_code_begin[], __scaler_code_end[];

/* Copies the code from BEGIN up to END to the end of MEMORY, whose SIZE then
 * ends before it. Returns how far the copy is from the code, or 0 if there is
 * no room for it beside the NEEDED bytes. */
intptr_t copy_row_code(const char *begin, const char *end, void *memory,
                       size_t *size, size_t needed);
#else
#define ROW_CODE
#define SCALER_CODE
#define FAR(fn) fn
#define SCALER_COPY(fn, ctx) fn
#endif

#endif /* _ROW_CODE_H_ */
