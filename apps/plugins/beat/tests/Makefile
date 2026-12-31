# SPDX-License-Identifier: GPL-2.0-or-later
# Metronome's beats, counted on an output that keeps the time of every click:
# ../../testing/tests.make says how to run this
TESTS := timing_test change_test tapping_test track_test click_test
FUZZERS := track_fuzz
include ../../testing/tests.make

FIXED_POINT := ../../../../lib/fixedpoint

# -m32: a long is as large as on the players
CFLAGS += -O2 -m32 -I. -I$(FIXED_POINT)
PLAYED := output.c ../engine.c ../sequence.c $(HEADERS)

$(OUT)/timing_test: timing_test.c ../rhythm.c $(PLAYED)
$(OUT)/change_test: change_test.c ../tapping.c $(PLAYED)
$(OUT)/tapping_test: tapping_test.c ../tapping.c $(HEADERS)
$(OUT)/track_test: track_test.c ../tempo_file.c $(PLAYED)
$(OUT)/click_test: click_test.c ../click.c $(FIXED_POINT)/fixedpoint.c \
	$(HEADERS)
$(OUT)/track_fuzz: track_fuzz.c ../tempo_file.c ../sequence.c $(HEADERS)
