# SPDX-License-Identifier: GPL-2.0-or-later
# The wave viewer's parser and its columns: ../../testing/tests.make says how
# to run this
TESTS := wave_test
FUZZERS := wave_fuzz
include ../../testing/tests.make

CFLAGS += -I../.. -DOVERVIEW_COLUMNS=240
PARTS := support.c ../wave.c ../overview.c ../view.c \
	../../lib/ui/ui_numbers.c $(HEADERS)

$(OUT)/wave_test: wave_test.c $(PARTS)
$(OUT)/wave_fuzz: wave_fuzz.c $(PARTS)
