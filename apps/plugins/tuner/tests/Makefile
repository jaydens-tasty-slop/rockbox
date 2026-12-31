# SPDX-License-Identifier: GPL-2.0-or-later
# What Tuner makes of made-up sounds: ../../testing/tests.make says how to run
# this
TESTS := sound_test note_test tone_test
include ../../testing/tests.make

FIXED_POINT := ../../../../lib/fixedpoint

CFLAGS += -O2 -I. -I$(FIXED_POINT)

$(OUT)/sound_test: sound_test.c ../pitch.c ../notes.c ../../lib/ui/ui_numbers.c $(HEADERS)
$(OUT)/note_test: note_test.c ../follower.c ../notes.c $(HEADERS)
$(OUT)/tone_test: tone_test.c ../tone.c ../notes.c $(FIXED_POINT)/fixedpoint.c \
	$(HEADERS)
