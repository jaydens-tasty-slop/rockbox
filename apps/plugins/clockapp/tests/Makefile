# SPDX-License-Identifier: GPL-2.0-or-later
# What Clock knows, on a player whose time the tests move on:
# ../../testing/tests.make says how to run this
TESTS := alarm_test running_test game_test text_test
include ../../testing/tests.make

# -m32: a long and a time_t are as large as on the players. The core's mktime()
# overflows in 2038, as it does there.
CFLAGS += -m32 -fwrapv -I. -D_GNU_SOURCE
include ../../testing/texts.make
PARTS := player.c $(addprefix ../,calendar.c game.c running_time.c sound.c \
	state.c stopwatch.c timers.c) $(HEADERS) $(TEXTS)

$(OUT)/alarm_test: INCLUDED := ../alarms.c
$(OUT)/alarm_test: alarm_test.c ../alarms.c $(PARTS)
$(OUT)/running_test: running_test.c ../alarms.c $(PARTS)
$(OUT)/game_test: game_test.c ../alarms.c $(PARTS)
$(OUT)/text_test: text_test.c ../alarms.c $(PARTS)
