# SPDX-License-Identifier: GPL-2.0-or-later
# What the file tools know, on a card of some 25,000 small files:
# ../../testing/tests.make says how to run this
TESTS :=
include ../../testing/tests.make
include ../../testing/texts.make

CFLAGS += -I. -I../..
MODEL := paths file_kind text_match results playlist_file finder \
	folder_names largest folder_count hash hash_list song play_time numbers
OTHERS := ../../lib/folder_walk.c \
	../../lib/md5.c ../../lib/ui/ui_path.c ../../lib/ui/ui_utf8.c $(TEXTS)

test: run-card
run-card: $(OUT)/filetools_test
	$(in_empty_folder) mkdir card && $< card

$(OUT)/filetools_test: filetools_test.c support.c $(MODEL:%=../%.c) $(OTHERS) \
		$(HEADERS)
	$(build_program)
