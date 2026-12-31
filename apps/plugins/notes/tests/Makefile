# SPDX-License-Identifier: GPL-2.0-or-later
# What Notes knows: ../../testing/tests.make says how to run this
TESTS := notes_test
include ../../testing/tests.make

CFLAGS += -I. -I../..
MODEL := card document encoding line note rows summary wrap
LIBRARY := $(addprefix ../../lib/ui/,ui_files.c ui_path.c ui_utf8.c ui_files.h)
PARTS := support.c model.c $(MODEL:%=../%.c) $(LIBRARY) $(HEADERS)

fuzz: fuzz-notes
fuzz-notes: $(OUT)/notes_fuzz
	$(call run_libfuzzer,-max_len=12000)

$(OUT)/notes_test: notes_test.c $(PARTS)
$(OUT)/notes_fuzz: notes_fuzz.c $(PARTS)
	$(build_libfuzzer)
