/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "colors.h"
#include "plugintexts/periodic_table.h"

static const struct { ui_text_id name; ui_color color; } categories[] = {
    [NONMETAL]        = { PERIODIC_NONMETAL,        0x3FA34D },
    [NOBLE_GAS]       = { PERIODIC_NOBLE_GAS,       0x8E5BD0 },
    [ALKALI]          = { PERIODIC_ALKALI,          0xD9483B },
    [ALKALINE_EARTH]  = { PERIODIC_ALKALINE_EARTH,  0xE0862B },
    [METALLOID]       = { PERIODIC_METALLOID,       0x1C9C94 },
    [HALOGEN]         = { PERIODIC_HALOGEN,         0x2E8FD8 },
    [POST_TRANSITION] = { PERIODIC_POST_TRANSITION, 0x6C86A6 },
    [TRANSITION]      = { PERIODIC_TRANSITION,      0xBF9A24 },
    [LANTHANIDE]      = { PERIODIC_LANTHANIDE,      0xD85C9E },
    [ACTINIDE]        = { PERIODIC_ACTINIDE,        0x9A6A45 },
    [UNCLASSIFIED]    = { PERIODIC_NOT_KNOWN,       0x808080 },
};

/* With a palette the tints are all the colours there are room for, and
 * stronger ones are easier to tell apart */
#ifdef HAVE_LCD_PALETTE
#define TINT_PERCENT 60
#else
#define TINT_PERCENT 45
#endif

ui_color tint_of(enum category category)
{
    return ui_mix(ui_colors.surface, categories[category].color, TINT_PERCENT);
}

ui_color swatch_of(enum category category)
{
#ifdef HAVE_LCD_PALETTE
    return tint_of(category);
#else
    return categories[category].color;
#endif
}

/* The two greyish ones come last: with a palette they may have to share the
 * nearest grey */
void share_colors(void)
{
    static const unsigned char order[] = {
        TRANSITION, NONMETAL, ALKALI, ALKALINE_EARTH, METALLOID, HALOGEN,
        NOBLE_GAS, LANTHANIDE, ACTINIDE, POST_TRANSITION, UNCLASSIFIED,
    };
    ui_color colors[ARRAYLEN(order)];

    for (unsigned i = 0; i < ARRAYLEN(order); i++)
        colors[i] = tint_of(order[i]);
    ui_use_colors(colors, ARRAYLEN(colors));
}

const char *category_name(enum category category)
{
    return ui_tr(categories[category].name);
}

ui_color category_color(enum category category)
{
    return categories[category].color;
}
