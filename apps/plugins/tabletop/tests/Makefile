# SPDX-License-Identifier: GPL-2.0-or-later
# The dice and the rules of darts: ../../testing/tests.make says how to run this
TESTS := dice_test score_test
include ../../testing/tests.make

CFLAGS += -O2 -I../..

$(OUT)/dice_test: dice_test.c ../dice_random.c ../dice_set.c ../dice_solid.c \
	../dice_solid_data.c ../../lib/tilt/angle.c $(HEADERS)
$(OUT)/score_test: score_test.c ../score_darts.c ../score_checkout.c \
	../score_game.c $(HEADERS)
