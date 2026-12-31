# SPDX-License-Identifier: GPL-2.0-or-later
# The worlds of the apps with a motion sensor: ../../testing/tests.make says how
# to run this. "make make_levels" builds what made ../marbletray/levels.c.
TESTS := canyon_test climb_test measure_test sand_test levels_test
include ../../testing/tests.make

CFLAGS += -O2 -I../..
HEADERS += $(wildcard ../*/*.h)

$(OUT)/canyon_test: canyon_test.c ../canyonkite/canyon.c
$(OUT)/climb_test: climb_test.c ../dewpoint/climb.c
$(OUT)/measure_test: measure_test.c ../spiritlevel/measure.c
$(OUT)/sand_test: sand_test.c ../sandpicture/sand.c
# plays every level of Marble Tray: too slow with sanitizers
$(OUT)/levels_test: CFLAGS := -std=gnu11 -O2 -Wall -Wextra -I../.. -DCHECK_ONLY
$(OUT)/levels_test: make_levels.c ../marbletray/levels.c ../marbletray/board.c
$(TESTS:%=$(OUT)/%): ../../lib/tilt/angle.c ../../lib/ui/ui_numbers.c $(HEADERS)

make_levels: $(OUT)/make_levels
$(OUT)/make_levels: CFLAGS := -std=gnu11 -O2 -Wall -Wextra -I../..
$(OUT)/make_levels: make_levels.c ../marbletray/board.c \
		../../lib/tilt/angle.c ../../lib/ui/ui_numbers.c \
		$(HEADERS)
	$(build_program)
.PHONY: make_levels
