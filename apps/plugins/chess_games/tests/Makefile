# SPDX-License-Identifier: GPL-2.0-or-later
# Reading and writing chess games: ../../testing/tests.make says how to run this
TESTS :=
include ../../testing/tests.make

RECORDS := ../../game_records
CHESS := ../../bluetooth/chess
MULTIPLAYER := ../../bluetooth/multiplayer
CFLAGS += -I$(RECORDS)/tests
HEADERS += $(wildcard $(CHESS)/*.h $(MULTIPLAYER)/*.h $(RECORDS)/*.h \
	$(RECORDS)/tests/*.h)

test: run-samples
run-samples: $(OUT)/pgn_test
	$(in_empty_folder) $< $(abspath samples.pgn)

$(OUT)/pgn_test: pgn_test.c ../pgn.c ../pgn_text.c $(RECORDS)/text_file.c \
		$(CHESS)/san.c $(CHESS)/chess_save.c $(CHESS)/chess_model.c \
		$(MULTIPLAYER)/mp_record.c $(RECORDS)/tests/card.c $(HEADERS)
	$(build_program)
