/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <errno.h>
#include "plugin.h"
#include "mp_record.h"

#if (CONFIG_PLATFORM & PLATFORM_NATIVE)
#define LAST_ERROR  (*rb->__errno())
#else
#define LAST_ERROR  errno
#endif

/* The player's clock starts before this, where nobody has set it */
#define FIRST_YEAR  2025

static enum mp_record_result last_problem(void)
{
    return LAST_ERROR == ENOSPC ? MP_RECORD_NO_ROOM : MP_RECORD_CANT_WRITE;
}

void mp_record_open(struct mp_record *record, const char *folder,
                    const char *path)
{
    record->path = path;
    record->old_length = -1;
    record->length = 0;
    record->result = MP_RECORDED;
    if (!rb->dir_exists(folder))
        rb->mkdir(folder);
    record->file = rb->open(path, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (record->file < 0)
    {
        record->result = last_problem();
        return;
    }
    record->old_length = rb->ffilesize(record->file);
    if (record->old_length < 0)
        record->result = MP_RECORD_CANT_WRITE;
}

static void write_out(struct mp_record *record)
{
    if (record->result == MP_RECORDED
        && rb->write(record->file, record->buffer, record->length)
           != record->length)
        record->result = last_problem();
    record->length = 0;
}

void mp_record_text(struct mp_record *record, const char *text)
{
    while (*text)
    {
        if (record->length == sizeof(record->buffer))
            write_out(record);
        record->buffer[record->length++] = *text++;
    }
}

/* Half a game must not stay */
static void cut_back(const struct mp_record *record)
{
    int file;

    if (record->old_length == 0)
    {
        rb->remove(record->path);
        return;
    }
    file = rb->open(record->path, O_WRONLY);
    if (file < 0)
        return;
    rb->ftruncate(file, record->old_length);
    rb->close(file);
}

enum mp_record_result mp_record_close(struct mp_record *record)
{
    if (record->file < 0)
        return record->result;
    write_out(record);
    /* closing writes the last of it, so that can fail too */
    if (rb->close(record->file) < 0 && record->result == MP_RECORDED)
        record->result = last_problem();
    if (record->result != MP_RECORDED && record->old_length >= 0)
        cut_back(record);
    return record->result;
}

bool mp_record_date(char *date, int size, char between)
{
    const struct tm *now = rb->get_time();

    rb->snprintf(date, size, "%04d%c%02d%c%02d", now->tm_year + 1900, between,
                 now->tm_mon + 1, between, now->tm_mday);
    return now->tm_year + 1900 >= FIRST_YEAR;
}
