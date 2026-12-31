/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What libmikmod calls besides the plugin API (mikmod_supp.h) */
#define NO_MMSUPP_DEFINES
#include "../../mikmod/mikmod_supp.h"
#include "../common/format.h"

#define SPRINTF_SIZE 80         /* no buffer of the library is smaller */

char *mmsupp_strncat(char *text, const char *more, size_t count)
{
    char *end = text + rb->strlen(text);

    while (count-- > 0 && *more)
        *end++ = *more++;
    *end = '\0';
    return text;
}

int mmsupp_sprintf(char *text, const char *format, ...)
{
    va_list arguments;
    int length;

    va_start(arguments, format);
    length = rb->vsnprintf(text, SPRINTF_SIZE, format, arguments);
    va_end(arguments);
    return length;
}

void mmsupp_printf(const char *format, ...)
{
    (void)format;
}
