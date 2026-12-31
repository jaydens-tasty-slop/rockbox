/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Tiny Encryption Algorithm of David Wheeler and Roger Needham, with the
 * MD5 of the password and the salt as its key. Keybox was written by Nils
 * Wallménius. */
#include "crypt.h"
#include "vault.h"
#include "lib/md5.h"

#define ROUNDS 32
#define DELTA  0x9e3779b9

struct key { uint32_t word[4]; };

void wipe(void *memory, size_t size)
{
    volatile uint8_t *byte = memory;

    while (size--)
        *byte++ = 0;
}

static uint32_t read_word(const uint8_t *from)
{
    return from[0] | from[1] << 8 | from[2] << 16 | (uint32_t)from[3] << 24;
}

static void write_word(uint8_t *to, uint32_t word)
{
    for (int i = 0; i < 4; i++)
        to[i] = word >> (8 * i);
}

static void md5(struct key *digest, const void *data, size_t size)
{
    struct md5_s state;

    InitMD5(&state);
    AddMD5(&state, data, size);
    EndMD5(&state);
    for (int i = 0; i < 4; i++)
        digest->word[i] = state.p_digest[i];
    wipe(&state, sizeof(state));
}

void hash_password(uint8_t hash[HASH_SIZE], const char *password)
{
    struct key digest;

    md5(&digest, password, rb->strlen(password));
    for (int i = 0; i < 4; i++)
        write_word(hash + 4 * i, digest.word[i]);
    wipe(&digest, sizeof(digest));
}

/* The salt counts only up to its first zero byte: the first version took the
 * two together for a string */
static void make_key(struct key *key, const char *password,
                     const uint8_t salt[SALT_SIZE])
{
    char text[FIELD_SIZE + SALT_SIZE] = { 0 };
    size_t length = rb->strlcpy(text, password, FIELD_SIZE);

    length = MIN(length, FIELD_SIZE - 1);
    for (int i = 0; i < SALT_SIZE && salt[i]; i++)
        text[length++] = salt[i];
    md5(key, text, length);
    wipe(text, sizeof(text));
}

static void encrypt_block(uint8_t *block, const struct key *key)
{
    const uint32_t *k = key->word;
    uint32_t a = read_word(block), b = read_word(block + 4), sum = 0;

    for (int i = 0; i < ROUNDS; i++) {
        sum += DELTA;
        a += ((b << 4) + k[0]) ^ (b + sum) ^ ((b >> 5) + k[1]);
        b += ((a << 4) + k[2]) ^ (a + sum) ^ ((a >> 5) + k[3]);
    }
    write_word(block, a);
    write_word(block + 4, b);
}

static void decrypt_block(uint8_t *block, const struct key *key)
{
    const uint32_t *k = key->word;
    uint32_t a = read_word(block), b = read_word(block + 4);
    uint32_t sum = (uint32_t)DELTA * ROUNDS;

    for (int i = 0; i < ROUNDS; i++) {
        b -= ((a << 4) + k[2]) ^ (a + sum) ^ ((a >> 5) + k[3]);
        a -= ((b << 4) + k[0]) ^ (b + sum) ^ ((b >> 5) + k[1]);
        sum -= DELTA;
    }
    write_word(block, a);
    write_word(block + 4, b);
}

static void for_each_block(void (*change)(uint8_t *, const struct key *),
                           uint8_t *data, size_t size, const char *password,
                           const uint8_t salt[SALT_SIZE])
{
    struct key key;

    make_key(&key, password, salt);
    for (size_t at = 0; at + BLOCK_SIZE <= size; at += BLOCK_SIZE)
        change(data + at, &key);
    wipe(&key, sizeof(key));
}

void encrypt(uint8_t *data, size_t size, const char *password,
             const uint8_t salt[SALT_SIZE])
{
    for_each_block(encrypt_block, data, size, password, salt);
}

void decrypt(uint8_t *data, size_t size, const char *password,
             const uint8_t salt[SALT_SIZE])
{
    for_each_block(decrypt_block, data, size, password, salt);
}
