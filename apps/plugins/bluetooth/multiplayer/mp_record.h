/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A finished game as text that other programs read, behind those that are
 * already in a file */
#ifndef MP_RECORD_H
#define MP_RECORD_H

#include "plugin.h"

enum mp_record_result { MP_RECORDED, MP_RECORD_NO_ROOM, MP_RECORD_CANT_WRITE };

struct mp_record
{
    const char *path;
    int file;
    off_t old_length;                   /* the file's, before this game */
    enum mp_record_result result;       /* after a problem nothing is written */
    int length;
    char buffer[80];
};

/* Makes `folder` too. Write and close it whatever happened: closing tells. */
void mp_record_open(struct mp_record *record, const char *folder,
                    const char *path);
void mp_record_text(struct mp_record *record, const char *text);
/* If it isn't written, the file is as it was */
enum mp_record_result mp_record_close(struct mp_record *record);

/* Today, "2026-12-31" with '-' between; false: nobody has set the clock */
bool mp_record_date(char *date, int size, char between);

#endif /* MP_RECORD_H */
