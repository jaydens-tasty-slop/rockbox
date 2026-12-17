/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef STOCKFS_LARK_H
#define STOCKFS_LARK_H

#include <stdint.h>

/* A file in stock's file store, read in place (decoded); NULL if absent */
const void *lark_stock_file(const char *name, uint32_t *size);

/* Stock's setting NAME: copies up to SIZE bytes of its value to BUF and
 * returns the value's length, or -1 if there is none */
int lark_stock_setting(const char *name, void *buf, int size);

#endif /* STOCKFS_LARK_H */
