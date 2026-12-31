# SPDX-License-Identifier: GPL-2.0-or-later
# The lyrics' parsers and writers: ../../testing/tests.make says how to run this
TESTS := lyrics_test
FUZZERS := lyrics_fuzz
include ../../testing/tests.make

MODEL := stamps text_reader lyrics line_builder parse tag_lyrics retime
LIBRARY := ../../lib/ui/ui_utf8.c
PARTS := support.c $(MODEL:%=../%.c) $(LIBRARY) $(HEADERS)

$(OUT)/lyrics_test: lyrics_test.c $(PARTS)
$(OUT)/lyrics_fuzz: lyrics_fuzz.c $(PARTS)
