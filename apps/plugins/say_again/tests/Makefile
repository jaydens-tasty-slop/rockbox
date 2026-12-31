# SPDX-License-Identifier: GPL-2.0-or-later
# What Obbo hears and how it says it again, with made-up voices in a made-up
# room: ../../testing/tests.make says how to run this
TESTS := phrase_test voices_test talk_test
include ../../testing/tests.make

FIXED_POINT := ../../../../lib/fixedpoint

# -m32: a long is as large as on the players
CFLAGS += -O2 -m32 -D_GNU_SOURCE -I. -I$(FIXED_POINT)
VOICES := ../voices.c $(FIXED_POINT)/fixedpoint.c

$(OUT)/phrase_test: phrase_test.c ../phrase.c $(HEADERS)
$(OUT)/voices_test: voices_test.c $(VOICES) $(HEADERS)
$(OUT)/talk_test: talk_test.c player.c ../talk.c ../ear.c ../phrase.c \
	../speaker.c ../keep.c ../../lib/ui/ui_path.c ../../lib/ui/ui_utf8.c \
	$(VOICES) $(HEADERS)
