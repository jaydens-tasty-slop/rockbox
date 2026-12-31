/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The pool that libmikmod takes its memory from: here each piece is one of
 * its own, so that the sanitizers see where it ends (app.c) */
#ifndef TEST_TLSF_H
#define TEST_TLSF_H

#include <stddef.h>

size_t init_memory_pool(size_t size, void *pool);
void destroy_memory_pool(void *pool);
void *tlsf_malloc(size_t size);
void tlsf_free(void *piece);
void *tlsf_realloc(void *piece, size_t size);
void *tlsf_calloc(size_t count, size_t size);

#endif
