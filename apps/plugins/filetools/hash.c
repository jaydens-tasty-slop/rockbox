/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "hash.h"

#define PIECE_SIZE 4096

static int file = -1;
static uint32_t done, total;
static struct md5_s md5;
static char text[HASH_SIZE];
static char piece[PIECE_SIZE] __attribute__((aligned(4)));

bool hash_start(const char *path)
{
    hash_stop();
    text[0] = '\0';
    file = rb->open(path, O_RDONLY);
    if (file < 0)
        return false;
    done = 0;
    total = rb->ffilesize(file);
    InitMD5(&md5);
    return true;
}

void hash_stop(void)
{
    if (file >= 0)
        rb->close(file);
    file = -1;
}

enum hash_state hash_step(void)
{
    ssize_t size = file >= 0 ? rb->read(file, piece, PIECE_SIZE) : -1;

    if (size > 0) {
        AddMD5(&md5, piece, size);
        done += size;
        return HASH_RUNNING;
    }
    hash_stop();
    if (size < 0)
        return HASH_FAILED;
    EndMD5(&md5);
    psz_md5_hash(text, &md5);
    return HASH_DONE;
}

const char *hash_text(void)
{
    return text;
}

uint32_t hash_bytes_done(void)
{
    return done;
}

uint32_t hash_bytes_total(void)
{
    return total;
}
