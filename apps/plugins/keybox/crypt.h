/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How keybox.dat is encrypted. It is what the file has always had, so that
 * older versions can open it: simple protection, not a strong one. */
#ifndef KEYBOX_CRYPT_H
#define KEYBOX_CRYPT_H

#include "plugin.h"

#define SALT_SIZE  4
#define BLOCK_SIZE 8                    /* only whole blocks are encrypted */
#define HASH_SIZE  16

/* What shows in the file that the password is right */
void hash_password(uint8_t hash[HASH_SIZE], const char *password);

void encrypt(uint8_t *data, size_t size, const char *password,
             const uint8_t salt[SALT_SIZE]);
void decrypt(uint8_t *data, size_t size, const char *password,
             const uint8_t salt[SALT_SIZE]);

/* Zeroes that the compiler can't leave out, though nothing reads them */
void wipe(void *memory, size_t size);

#endif
