# SPDX-License-Identifier: GPL-2.0-or-later
# What Calendar knows, and its dates against Python's (with dateutil):
# ../../testing/tests.make says how to run this
TESTS := calendar_test
include ../../testing/tests.make

CFLAGS += -I. -I../..
MODEL := dates repeat item zone ics ics_rule memo card \
	store_files store_load store_query store_table store_write
LIBRARY := ../../lib/ui/ui_files.c ../../lib/ui/ui_numbers.c \
	../../lib/ui/ui_utf8.c ../../lib/ui/ui_files.h
PARTS := support.c $(MODEL:%=../%.c) $(LIBRARY) $(HEADERS)

test: run-python
run-python: $(OUT)/calendar_test
	$(in_empty_folder) python3 $(abspath check.py) $<

fuzz: fuzz-python fuzz-files
fuzz-python: $(OUT)/calendar_test
	$(in_empty_folder) python3 $(abspath check.py) $< $(SECONDS)
fuzz-files: $(OUT)/calendar_fuzz
	$(call run_libfuzzer,-max_len=4096 -dict=$(abspath ics.dict))

$(OUT)/calendar_test: calendar_test.c $(PARTS)
$(OUT)/calendar_fuzz: calendar_fuzz.c $(PARTS)
	$(build_libfuzzer)
