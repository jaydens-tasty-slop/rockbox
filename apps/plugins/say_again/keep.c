/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "keep.h"
#include "lib/ui/ui_path.h"

#define RATE            44100
#define SAMPLE_BYTES    2
#define PIECES          6       /* of the buffer's size, each time */

struct wav_header {
    char riff[4];
    uint32_t riff_size;
    char wave[4], format[4];
    uint32_t format_size;
    uint16_t format_tag, channels;
    uint32_t rate, bytes_per_second;
    uint16_t block_align, bits;
    char data[4];
    uint32_t data_size;
} __attribute__((packed));

static struct speech speech;
static char path[MAX_PATH];
static int file, bytes_written;

static bool write_header(void)
{
    struct wav_header header = {
        .riff = { 'R', 'I', 'F', 'F' }, .wave = { 'W', 'A', 'V', 'E' },
        .format = { 'f', 'm', 't', ' ' }, .data = { 'd', 'a', 't', 'a' },
        .riff_size = htole32(sizeof(header) - 8 + bytes_written),
        .format_size = htole32(16), .format_tag = htole16(1),
        .channels = htole16(1), .rate = htole32(RATE),
        .bytes_per_second = htole32(RATE * SAMPLE_BYTES),
        .block_align = htole16(SAMPLE_BYTES), .bits = htole16(16),
        .data_size = htole32(bytes_written),
    };

    return rb->write(file, &header, sizeof(header)) ==
           (ssize_t)sizeof(header);
}

bool keep_start(const struct recording *recording, enum voice voice)
{
    const char *folder = rb->global_settings->rec_directory;

    if (!rb->strcmp(folder, "/"))
        folder = "";
    else if (!rb->dir_exists(folder))
        rb->mkdir(folder);
    if (!rb->create_numbered_filename(path, folder, "obbo_", ".wav", 4
                                      IF_CNFN_NUM_(, NULL)))
        return false;
    file = rb->open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (file < 0)
        return false;
    bytes_written = 0;
    speech_start(&speech, recording, voice, RATE);
    if (write_header())
        return true;
    rb->close(file);
    rb->remove(path);
    return false;
}

static bool finish(void)
{
    bool complete = rb->lseek(file, 0, SEEK_SET) == 0 && write_header();

    return rb->close(file) == 0 && complete;
}

enum keeping keep_more(void)
{
    static int16_t samples[512];

    for (int i = 0; i < PIECES; i++) {
        int count = speech_read(&speech, samples, ARRAYLEN(samples));
        int size = count * SAMPLE_BYTES;

        if (rb->write(file, samples, size) != size) {   /* the card is full */
            rb->close(file);
            rb->remove(path);
            return KEEP_FAILED;
        }
        bytes_written += size;
        if (count < (int)ARRAYLEN(samples))
            return finish() ? KEEP_DONE : KEEP_FAILED;
    }
    return KEEP_GOES_ON;
}

const char *keep_name(void)
{
    return path_name(path);
}
