/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Statistics as tiles, the same for every card game. */
#ifndef CARDS_CARD_RECORDS_H
#define CARDS_CARD_RECORDS_H

#include "lib/ui/ui.h"

struct card_record { const char *label; char value[16]; };

void card_record_number(struct card_record *record, const char *label,
                        uint32_t number);
/* The same with a dash for 0, which stands for "none yet" */
void card_record_best(struct card_record *record, const char *label,
                      uint32_t number);
void card_record_percent(struct card_record *record, const char *label,
                         uint32_t part, uint32_t whole);

/* Two in a row; `highlighted` has the colour of what matters most. If a large
 * font leaves the tiles no room for their values they are a list, which
 * scrolls with card_records_event(). */
void card_records_draw(struct rect area, const struct card_record *records,
                       int count, int highlighted);
bool card_records_event(const struct ui_event *event);

#endif
