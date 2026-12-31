# SPDX-License-Identifier: GPL-2.0-or-later
# The rules of the card games: ../../testing/tests.make says how to run this.
# "make find_winnable" builds what made ../solitaire_deals.c.
TESTS := blackjack_test blackjack_file_test solitaire_test
include ../../testing/tests.make

# millions of rounds: no sanitizers
CFLAGS := -std=gnu11 -O2 -Wall -Wextra

$(OUT)/blackjack_test: blackjack_test.c ../blackjack_rules.c \
	../blackjack_strategy.c ../card.c $(HEADERS)
# with a plugin.h, a lib/ui/ui.h and headers of texts of its own, in file/
$(OUT)/blackjack_file_test: CFLAGS += -Ifile -idirafter ../..
$(OUT)/blackjack_file_test: blackjack_file_test.c ../blackjack.c \
	../blackjack_rules.c ../card.c ../card_save.c ../../lib/highscore.c \
	../../lib/ui/ui_saved.c ../../lib/ui/ui_files.c \
	$(HEADERS) $(wildcard file/*.h file/*/*.h file/lib/ui/*.h)
$(OUT)/solitaire_test: solitaire_test.c ../solitaire_rules.c \
	../solitaire_advice.c ../card.c $(HEADERS)

find_winnable: $(OUT)/find_winnable
$(OUT)/find_winnable: find_winnable.c ../solitaire_rules.c ../card.c $(HEADERS)
	$(build_program)
.PHONY: find_winnable
