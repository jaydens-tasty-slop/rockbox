# SPDX-License-Identifier: GPL-2.0-or-later
# What a search finds, in the languages the names are in:
# ../../testing/tests.make says how to run this
TESTS :=
include ../../testing/tests.make
include ../../testing/texts.make

# the card of Find Files' tests has the plugin API that this needs
CFLAGS += -I../../filetools/tests -I../..
MODEL := ../search.c ../elements.c ../../filetools/text_match.c \
	../../filetools/tests/support.c

test: run-search
run-search: $(OUT)/search_test
	$(in_empty_folder) $< $(abspath ../lang)

$(OUT)/search_test: search_test.c $(MODEL) $(HEADERS) \
		$(OUT)/plugintexts/periodic_table.h
	$(build_program)
