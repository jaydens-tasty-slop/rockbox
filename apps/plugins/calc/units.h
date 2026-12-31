/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Units of measurement, by kind. */
#ifndef CALC_UNITS_H
#define CALC_UNITS_H

#include "lib/ui/ui_texts.h"

struct unit {
    ui_text_id name;            /* CALC_KILOMETRES */
    ui_text_id symbol_text;     /* "sq m"; 0: `symbol` */
    const char *symbol;         /* "km", the same in every language */
    /* value * factor + offset is the value in the kind's base unit */
    double factor, offset;
    bool per;                   /* as miles per gallon: factor / value */
};

struct unit_kind {
    ui_text_id name;            /* CALC_LENGTH */
    const struct unit *units;
    int count;
    int usual_from, usual_to;   /* the two to begin with */
};

extern const struct unit_kind unit_kinds[];
extern const int unit_kind_count;

/* false: no answer, as for 0 miles per gallon */
bool unit_convert(double value, const struct unit *from,
                  const struct unit *to, double *result);

#endif
