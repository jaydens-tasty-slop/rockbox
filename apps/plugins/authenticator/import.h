/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Accounts from a text file with an otpauth:// line for each. */
#ifndef AUTHENTICATOR_IMPORT_H
#define AUTHENTICATOR_IMPORT_H

#include "otpauth.h"

enum import_problem {
    /* 1 to OTPAUTH_OTHER_ALGORITHM are enum otpauth_result's */
    IMPORT_LINE_TOO_LONG = OTPAUTH_OTHER_ALGORITHM + 1,
    IMPORT_NOT_TEXT,            /* a zero byte in it */
    IMPORT_NO_ROOM,
    /* the name and the secret are here, but this isn't the same */
    IMPORT_OTHER_TYPE, IMPORT_OTHER_DIGITS, IMPORT_OTHER_PERIOD,
    IMPORT_HIGHER_COUNTER,      /* the file's: codes from here are too old */
    IMPORT_PROBLEMS,
    IMPORT_HERE = IMPORT_PROBLEMS,  /* it's here already: no problem */
    IMPORT_NEW = 0,
};

#define MOST_PROBLEMS 40

struct import_report {
    bool is_read;               /* false: the file can't be read */
    enum accounts_result saving;/* else nothing was added */
    int added;
    int here_already;           /* or with a lower counter in the file */
    int problem_count;          /* goes on past MOST_PROBLEMS */
    struct { uint16_t line; uint8_t problem; } problems[MOST_PROBLEMS];
    bool is_on_card;            /* see import_is_complete() */
};

#define IMPORT_LINE_SIZE 1200

/* Memory while a file is read */
struct import_work {
    char line[IMPORT_LINE_SIZE];
    struct account from_text, from_card;
};

/* IMPORT_NEW: it can be added, as "Name 2" where another account has its
 * name. Else IMPORT_HERE or in what they differ, and it has the name of the
 * one that is here. */
int import_find_or_name(struct account *account);

/* Adds all that is good in the file, and saves */
void import_file(const char *path, struct import_report *report,
                 struct import_work *memory);
/* Every account in the file was found in the accounts' file when both were
 * read once more afterwards. Else the text file is still needed. */
bool import_is_complete(const struct import_report *report);

#endif
