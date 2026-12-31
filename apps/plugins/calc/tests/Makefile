# SPDX-License-Identifier: GPL-2.0-or-later
# The calculator's engine: ../../testing/tests.make says how to run this
TESTS := engine_test
include ../../testing/tests.make
include ../../testing/texts.make
CFLAGS += -I.

ENGINE := maths number token evaluate editor calculator history bits units \
	resistance equations

$(OUT)/engine_test: engine_test.c $(ENGINE:%=../%.c) $(HEADERS) \
	$(OUT)/plugintexts/calc.h
