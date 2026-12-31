# SPDX-License-Identifier: GPL-2.0-or-later
# Tests of the core on a PC, not part of Rockbox's build:
#
#     make -C apps/tests test                 quick, the same cases every time
#     make -C apps/tests fuzz SECONDS=300     other cases, for that long
#     CASE=1234 OUT/buffering_test_32         one random case, step by step
#
# buffering_test_4 and _32: buffering.c as players with that cache line have it.
OUT ?= /tmp/rockbox-plugin-tests/core
override OUT := $(abspath $(OUT))
SECONDS ?= 60
# -m32 -fshort-enums: the handles are as large as on the players
CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra -Wno-sign-compare \
	-m32 -fshort-enums -fsanitize=address,undefined \
	-fno-sanitize-recover=all -I$(OUT) -I../../firmware/include \
	-I../../firmware/export

.PHONY: test fuzz
.SECONDARY:
test: run-4 run-32
fuzz: fuzz-4 fuzz-32
run-%: $(OUT)/buffering_test_%
	$<
fuzz-%: $(OUT)/buffering_test_%
	$< $(SECONDS)

# Its headers need a player: the test has what it takes from them
$(OUT)/buffering.inc: ../buffering.c
	@mkdir -p $(OUT)
	sed 's/^ *# *include.*//' $< > $@

$(OUT)/buffering_test_%: buffering_test.c $(OUT)/buffering.inc ../buffering.h \
		../../firmware/export/config/ourplayers.h
	$(CC) $(CFLAGS) -DCACHE_LINE=$* $< ../../firmware/common/linked_list.c -o $@
