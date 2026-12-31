# SPDX-License-Identifier: GPL-2.0-or-later
# Pitch & Speed's numbers and its A-B repeat, on a player that only remembers
# what it is told: ../../testing/tests.make says how to run this
TESTS := tuning_test arguments_test loop_test
include ../../testing/tests.make

# -m32: a long is as large as on the players. -I../..: lib/arg_helper.h
CFLAGS += -m32 -I. -I../..
include ../../testing/texts.make
PLAYER := player_stub.c ../player.c ../tuning.c ../../lib/ui/ui_path.c \
	../../lib/ui/ui_utf8.c $(HEADERS)

$(OUT)/tuning_test: tuning_test.c $(PLAYER)
$(OUT)/arguments_test: INCLUDED := ../arguments.c
$(OUT)/arguments_test: arguments_test.c ../arguments.c \
	../../lib/arg_helper.c $(filter-out %/ui_format.c,$(TEXTS)) $(PLAYER)
$(OUT)/loop_test: loop_test.c ../loop.c $(PLAYER)
