# SPDX-License-Identifier: GPL-2.0-or-later
# How often the Visualizer draws, on players of different speeds:
# ../../testing/tests.make says how to run this
TESTS := pacing_test
include ../../testing/tests.make

CFLAGS += -I.
$(OUT)/pacing_test: pacing_test.c ../pacing.c plugin.h lib/ui/ui.h $(HEADERS)
