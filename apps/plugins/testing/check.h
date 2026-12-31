/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the plugins' tests say facts with. A test goes on after one that is
 * wrong; main() ends with "return check_result();". */
#ifndef TESTING_CHECK_H
#define TESTING_CHECK_H

#include <math.h>
#include <stdio.h>
#include <string.h>

static int facts_checked, facts_wrong;

#define CHECK(fact) \
    check_fact((fact), __FILE__, __LINE__, #fact)
#define CHECK_NUMBER(value, wanted) \
    check_number((value), (wanted), 0, __FILE__, __LINE__, #value)
#define CHECK_NEAR(value, wanted, tolerance) \
    check_number((value), (wanted), (tolerance), __FILE__, __LINE__, #value)
#define CHECK_TEXT(value, wanted) \
    check_text((value), (wanted), __FILE__, __LINE__, #value)

static inline void check_fact(int is_right, const char *file, int line,
                              const char *fact)
{
    facts_checked++;
    if (is_right)
        return;
    facts_wrong++;
    printf("%s:%d: not so: %s\n", file, line, fact);
}

static inline void check_number(double value, double wanted, double tolerance,
                                const char *file, int line, const char *what)
{
    facts_checked++;
    if (fabs(value - wanted) <= tolerance)
        return;
    facts_wrong++;
    printf("%s:%d: %s is %.10g, not %.10g\n", file, line, what, value, wanted);
}

static inline void check_text(const char *value, const char *wanted,
                              const char *file, int line, const char *what)
{
    facts_checked++;
    if (strcmp(value, wanted) == 0)
        return;
    facts_wrong++;
    printf("%s:%d: %s is \"%s\", not \"%s\"\n", file, line, what, value,
           wanted);
}

/* main()'s result */
static inline int check_result(void)
{
    printf("%d facts checked, %d wrong\n", facts_checked, facts_wrong);
    fflush(stdout);             /* the sanitizer that looks for leaks ends it */
    return facts_wrong != 0;
}

#endif
