# SPDX-License-Identifier: GPL-2.0-or-later
# Reading and writing go games: ../../testing/tests.make says how to run this
TESTS :=
include ../../testing/tests.make

RECORDS := ../../game_records
GO := ../../bluetooth/go
MULTIPLAYER := ../../bluetooth/multiplayer
CFLAGS += -I$(RECORDS)/tests
HEADERS += $(wildcard $(GO)/*.h $(MULTIPLAYER)/*.h $(RECORDS)/*.h \
	$(RECORDS)/tests/*.h)

test: run-samples
run-samples: $(OUT)/sgf_test
	$(in_empty_folder) $< $(abspath samples.sgf)

$(OUT)/sgf_test: sgf_test.c ../sgf.c ../sgf_text.c ../go_board.c \
		$(RECORDS)/text_file.c $(GO)/go_model.c $(GO)/go_save.c \
		$(MULTIPLAYER)/mp_record.c $(RECORDS)/tests/card.c $(HEADERS)
	$(build_program)
