/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_number_signs.h"
#include "ui_texts.h"
#include "plugintexts/ui.h"

void ui_number_signs(char *number)
{
    char decimal = ui_tr(UI_DECIMAL_SIGN)[0];
    const char *thousands = ui_tr(UI_THOUSANDS_SIGN);
    bool has_thousands = !thousands[1];         /* else it is a word: none */
    char *out = number;

    for (; *number; number++)
        if (*number == '.')
            *out++ = decimal;
        else if (*number != ',')
            *out++ = *number;
        else if (has_thousands)
            *out++ = thousands[0];
    *out = '\0';
}
