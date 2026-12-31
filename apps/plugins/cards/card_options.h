/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A screen of options, the same for every card game. */
#ifndef CARDS_CARD_OPTIONS_H
#define CARDS_CARD_OPTIONS_H

#include "lib/ui/ui.h"
#include "card_texts.h"

struct card_option {
    ui_text_id label;
    const ui_text_id *choices;          /* neither of these: on or off */
    const uint8_t *numbers;
    int count;                          /* of the choices */
    uint8_t *value;                     /* the choice's index */
};

struct card_options {
    const struct card_option *options;
    int count;
    void (*changed)(int index);
};

void card_options_open(const struct card_options *options);

#endif
