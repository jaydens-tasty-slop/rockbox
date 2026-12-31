# SPDX-License-Identifier: GPL-2.0-or-later
# The MIDI and the module player without their screens, with songs that the
# tests write, and list_test the app and its play screen, with a player around
# them that is in screens/: ../../testing/tests.make says how to run this
TESTS := notes_test modules_test list_test
include ../../testing/tests.make
include ../../testing/texts.make

FIXED_POINT := ../../../../lib/fixedpoint
MIKMOD := ../../mikmod

# -m32: a long is as large as on the players. The engines are old and shift
# numbers below 0 to the left, which gcc and clang do as they mean it. libmikmod
# is not to think that this is Unix.
CFLAGS += -m32 -fno-sanitize=shift -I. -I../.. -I$(FIXED_POINT) \
	-DHAVE_MODERN_PLUGINS -DMIKMOD_STATIC \
	-Uunix -U__unix -U__unix__
APP := app.c songs.c ../common/words.c ../../lib/ui/ui_path.c \
	../../lib/ui/ui_utf8.c $(HEADERS) $(TEXTS) \
	$(wildcard ../*/*.h lib/*/*.h)
NOTES := $(APP) $(filter-out ../notes/falling.c,$(wildcard ../notes/*.c)) \
	$(addprefix ../../midi/,guspat.c sequencer.c synth.c) \
	$(FIXED_POINT)/fixedpoint.c
MODULES := $(APP) $(filter-out ../modules/pattern.c,$(wildcard ../modules/*.c))
MIKMOD_SOURCES := $(filter-out %/mikmod.c %/strdup.c,$(wildcard $(MIKMOD)/*.c))

# Both formats have the app's texts in them, so testing/texts.c does without
$(addprefix $(OUT)/,notes_test modules_test notes_fuzz modules_fuzz): \
	CFLAGS += -UAPP_TEXTS_H -DAPP_TEXTS_H='"app.h"'
$(OUT)/notes_test: notes_test.c $(NOTES)
$(OUT)/modules_test: modules_test.c $(MODULES) \
	$(MIKMOD_SOURCES:$(MIKMOD)/%.c=$(OUT)/mikmod/%.o)

# The app finds plugin.h in screens/, and the UI library's own headers
SCREENS := $(wildcard screens/*) $(addprefix ../../lib/ui/,ui_path.c ui_rect.c \
	ui_utf8.c) $(TEXTS) \
	$(addprefix ../common/,app.c folder.c options.c player.c screen_play.c \
	strip.c)
$(OUT)/list_test: CFLAGS := -Iscreens $(filter-out -I.,$(CFLAGS)) \
	-DTEXTS_FOR_midi
$(OUT)/list_test: list_test.c $(SCREENS) $(HEADERS) $(wildcard ../common/*.h)

# The library is large: in pieces, several can be made at once
$(OUT)/mikmod/%.o: $(MIKMOD)/%.c $(wildcard $(MIKMOD)/*.h) plugin.h tlsf.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -w -c $< -o $@

# Each has a folder of its own for what it finds

fuzz: fuzz-notes fuzz-modules
fuzz-%: $(OUT)/%_fuzz $(OUT)/seeds
	@mkdir -p $(OUT)/$*.fuzz/corpus
	cd $(OUT)/$*.fuzz/corpus && $(OUT)/seeds $*
	cd $(OUT)/$*.fuzz && $(OUT)/$*_fuzz -max_total_time=$(SECONDS) \
		-max_len=6000 -timeout=60 -len_control=0 \
		-dict=$(abspath modules.dict) corpus

$(OUT)/seeds: seeds.c songs.c $(HEADERS)
	$(build_program)
$(OUT)/notes_fuzz: fuzz.c $(NOTES)
	$(build_libfuzzer)
$(OUT)/modules_fuzz: CFLAGS += -w
$(OUT)/modules_fuzz: fuzz.c $(MODULES) $(MIKMOD_SOURCES)
	$(build_libfuzzer)
