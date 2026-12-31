/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Texts cut at a whole letter */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_utf8.h"

static int failures;

/* In memory of just its size, for the sanitizer to see a step past the end */
static char *exactly(const char *text, size_t length)
{
    char *copy = malloc(length + 1);

    memcpy(copy, text, length);
    copy[length] = '\0';
    return copy;
}

static void check(const char *text, size_t size, const char *wanted)
{
    char *from = exactly(text, strlen(text)), *to = malloc(size);
    bool is_whole = ui_utf8_copy(to, from, size);

    if (strcmp(to, wanted) || is_whole != !strcmp(text, wanted)) {
        failures++;
        printf("FAILED \"%s\" in %d: \"%s\", wanted \"%s\"\n", text, (int)size,
               to, wanted);
    }
    free(from);
    free(to);
}

/* Cut at every length, a text keeps whole letters, and loses one at most */
static void check_every_length(const char *text)
{
    for (size_t size = 1; size <= strlen(text); size++) {
        char *to = malloc(size);
        size_t kept;

        ui_utf8_copy(to, text, size);
        kept = strlen(to);
        if (size - kept > 4 || strncmp(to, text, kept) ||
            ui_utf8_is_inside(text + kept)) {
            failures++;
            printf("FAILED \"%s\" in %d: %d\n", text, (int)size, (int)kept);
        }
        free(to);
    }
}

static void check_size(const char *text, int left, int expected)
{
    int size = ui_utf8_size(text, left);

    if (size != expected) {
        failures++;
        printf("FAILED size of \"%s\" in %d: %d\n", text, left, size);
    }
}

static void check_sizes(void)
{
    check_size("a", 1, 1);
    check_size("ж", 2, 2);
    check_size("€", 3, 3);
    check_size("\xf0\x9f\x8e\xb5", 4, 4);
    /* cut, or not UTF-8 */
    check_size("a", 0, 0);
    check_size("€", 2, 0);
    check_size("\xe2\x82", 4, 0);
    check_size("\xe9 ", 2, 0);
    check_size("\x80", 1, 0);
    check_size("\xc0\x80", 2, 0);
    check_size("\xf5\x80\x80\x80", 4, 0);
}

static void check_blank(const char *text, bool expected)
{
    if (ui_is_blank(text) != expected) {
        failures++;
        printf("FAILED is \"%s\" blank?\n", text);
    }
}

int main(void)
{
    check_sizes();
    check_blank("", true);
    check_blank("  ", true);
    check_blank(" a", false);
    check("", 1, "");
    check("abc", 1, "");
    check("abc", 3, "ab");
    check("abc", 4, "abc");
    check("жук", 7, "жук");
    check("жук", 6, "жу");
    check("жук", 5, "жу");
    check("жук", 2, "");
    check("a€b", 4, "a");
    check("a€b", 5, "a€");
    check("a\xf0\x9f\x8e\xb5", 5, "a");
    check("a\xf0\x9f\x8e\xb5", 6, "a\xf0\x9f\x8e\xb5");
    /* not UTF-8, and left as it is */
    check("Caf\xe9 del mar", 20, "Caf\xe9 del mar");
    check("\x80\x80", 3, "\x80\x80");

    check_every_length("Не читается. Почините карту на ПК");
    check_every_length("読めません。パソコン \xf0\x9f\x8e\xb5!");
    if (failures == 0)
        printf("utf8: ok\n");
    return failures != 0;
}
