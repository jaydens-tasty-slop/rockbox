# SPDX-License-Identifier: GPL-2.0-or-later
# The picture file, sorting and the letters: ../../testing/tests.make says how
# to run this
TESTS := covers_test
include ../../testing/tests.make

CFLAGS += -I. -I../..
MODEL := block_picture card_sort mark_label picture_file shelf_layout

$(OUT)/covers_test: covers_test.c card.c $(MODEL:%=../%.c) ../../lib/ui/ui_rect.c \
	$(HEADERS)
