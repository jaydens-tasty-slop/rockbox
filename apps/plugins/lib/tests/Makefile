# SPDX-License-Identifier: GPL-2.0-or-later
# ui_files.c, and what apps save with it, on the core's own FAT code and a card
# in memory, with the power cut at every sector: ../../testing/tests.make says how to run this
STORES := cards tilt beat playerinfo junk highscore sudoku clock rocktrack match tuner configfile \
	authenticator
TESTS := ui_test text_test shapes_test targets_test input_test redraw_test poweroff_test lock_test game_keys_test speech_test touch_test ui_files_test apps_test keybox_test vault_test keybox_app_test text_editor_test \
	time_wheels_test \
	shortcuts_test reader_test goban_test $(STORES:%=%_store_test)
FUZZERS := ui_files_test
include ../../testing/tests.make
include ../../testing/texts.make

FIRMWARE := ../../../../firmware
CORE := fat file file_internal fileobj_mgr disk_cache pathfuncs rb_namespace \
	linked_list strmemccpy crc32 dir
CORE_OBJ := $(CORE:%=$(OUT)/core/%.o)
PLAIN := $(CFLAGS)
# The library's headers have the ids of its texts
$(TESTS:%=$(OUT)/%): $(OUT)/plugintexts/ui.h $(OUT)/lang.h
# core.h stands in for the core's own headers of a player
CARD_FLAGS := -include core.h -I. -I../.. -I$(FIRMWARE)/include \
	-I$(FIRMWARE)/export -I$(FIRMWARE)/kernel/include \
	-I$(FIRMWARE)/target/hosted
CFLAGS += $(CARD_FLAGS)

PARTS := player.c card.c ../ui/ui_files.c $(CORE_OBJ) $(HEADERS) \
	../ui/ui_files.h
CALENDAR := dates repeat item zone ics ics_rule memo card \
	store_files store_load store_query store_table store_write
APPS := $(CALENDAR:%=../../calendarapp/%.c) ../../notes/pins.c ../../notes/card.c \
	../../tabletop/safe_file.c ../ui/ui_numbers.c ../ui/ui_utf8.c

# What the UI library works out without drawing. This has a plugin.h of its
# own too, in player/, and needs no card
$(OUT)/ui_test: CFLAGS = $(PLAIN) -Iplayer -I../..
$(OUT)/ui_test: ui_test.c player/plugin.h $(wildcard ../ui/*.h) \
	$(addprefix ../ui/ui_,$(addsuffix .c,numbers path swipe utf8)) $(TEXTS)

# The shapes that the library draws, pixel by pixel. They have a plugin.h of
# their own, in shapes/, and need no card
$(OUT)/shapes_test: CFLAGS = $(PLAIN) -Ishapes -I../../../../lib/fixedpoint \
	-Wno-absolute-value
$(OUT)/shapes_test: shapes_test.c $(wildcard ../ui/*.h) shapes/plugin.h \
	$(addprefix ../ui/ui_,shapes.c strokes.c rect.c numbers.c) \
	../../../../lib/fixedpoint/fixedpoint.c

# Where lines end, with a plugin.h of its own, in text/
$(OUT)/text_test: CFLAGS = $(PLAIN) -Itext
$(OUT)/text_test: text_test.c ../ui/ui_text.c ../ui/ui_linebreak.c \
	../ui/ui_utf8.c $(wildcard ../ui/*.h) \
	$(wildcard text/*.h shapes/*.h)

# What can be tapped after a part of the screen was drawn
$(OUT)/targets_test: CFLAGS = $(PLAIN) -Ishapes
$(OUT)/targets_test: targets_test.c $(wildcard ../ui/*.h) shapes/plugin.h \
	../ui/ui_targets.c ../ui/ui_rect.c

# What the library makes of keys, with a plugin.h of its own, in input/
$(OUT)/input_test: CFLAGS = $(PLAIN) -Iinput
$(OUT)/input_test: input_test.c ../ui/ui_input.c $(wildcard ../ui/*.h) \
	$(wildcard input/*.h shapes/*.h)

$(OUT)/game_keys_test: CFLAGS = $(PLAIN) -Iinput -DTEST_SEVEN_KEYS
$(OUT)/game_keys_test: game_keys_test.c ../ui/ui_input.c \
	$(wildcard ../ui/*.h input/*.h shapes/*.h)

# What is drawn again after a key, with a plugin.h of its own, in redraw/
LOOP := $(wildcard ../ui/*.h redraw/*.h shapes/*.h) ../at_poweroff.h \
	../at_poweroff.c $(FIRMWARE)/events.c $(addprefix ../ui/ui_,screen.c \
	damage.c targets.c list.c rect.c anim.c numbers.c)
LOOP_FLAGS := $(PLAIN) -Iredraw -idirafter $(FIRMWARE)/export \
	-DHAVE_POWEROFF_EVENT
$(OUT)/redraw_test: CFLAGS = $(LOOP_FLAGS)
$(OUT)/redraw_test: redraw_test.c $(LOOP)

# An app told to save when the player switches off under one of Rockbox's menus
$(OUT)/poweroff_test: CFLAGS = $(LOOP_FLAGS)
$(OUT)/poweroff_test: poweroff_test.c $(LOOP)

# What pauses while the player is locked, with a plugin.h of its own, in lock/
$(OUT)/lock_test: CFLAGS = $(PLAIN) -Ilock
$(OUT)/lock_test: lock_test.c ../ui/ui_lock.c $(wildcard ../ui/*.h) \
	$(wildcard lock/*.h shapes/*.h)

# When the library speaks, with a plugin.h of its own, in speech/
$(OUT)/speech_test: CFLAGS = $(PLAIN) -Ispeech
$(OUT)/speech_test: speech_test.c ../ui/ui_speech.c $(wildcard ../ui/*.h) \
	$(wildcard speech/*.h shapes/*.h) ../ui/ui_rect.c

# What a finger's events come to in a plugin that is slow to draw
$(OUT)/touch_test: CFLAGS = $(PLAIN) -Itouch
$(OUT)/touch_test: touch_test.c ../touch_edges.h $(wildcard touch/*.h) \
	../touch_edges.c ../../../gesture.c

# A time and a date on wheels, with a plugin.h of its own, in wheels/
$(OUT)/time_wheels_test: CFLAGS = $(PLAIN) -Iwheels -I../..
$(OUT)/time_wheels_test: time_wheels_test.c $(wildcard ../ui/*.h) \
	$(wildcard wheels/*.h shapes/*.h) ../set_clock.c ../set_clock.h \
	../time_wheels.c ../time_wheels.h ../wheel_row.c ../wheel_row.h \
	$(addprefix ../ui/ui_,wheel.c date.c rect.c numbers.c) $(TEXTS)

$(OUT)/ui_files_test: ui_files_test.c $(PARTS)
$(OUT)/apps_test: apps_test.c $(APPS) $(PARTS)
$(OUT)/keybox_test: INCLUDED := ../../keybox.c ../md5.c
$(OUT)/keybox_test: keybox_test.c ../../keybox.c ../md5.c $(PARTS)
$(OUT)/vault_test: INCLUDED := ../../keybox.c old_keybox.h ../../keybox/vault.h
$(OUT)/vault_test: vault_test.c old_keybox.c old_keybox.h ../../keybox.c \
	../../keybox/vault.c ../../keybox/crypt.c ../../keybox/vault.h \
	../md5.c $(PARTS)
# Its screens, with the UI library played by the test
$(OUT)/plugintexts/keybox.h $(OUT)/plugintexts/rocktrack.h: \
		$(OUT)/plugintexts/%.h: ../../%/lang/english.lang $(OUT)/lang.h \
		$(ROOT)/tools/plugin_texts.pl
	@perl $(ROOT)/tools/plugin_texts.pl header test ../../$*/lang $(@D)
	@perl $(ROOT)/tools/plugin_texts.pl rockbox test ../../$*/lang $(@D)
$(OUT)/plugintexts/text_editor.h: ../../lang/text_editor/english.lang \
		$(OUT)/lang.h $(ROOT)/tools/plugin_texts.pl
	@perl $(ROOT)/tools/plugin_texts.pl header test $(<D) $(@D)
	@perl $(ROOT)/tools/plugin_texts.pl rockbox test $(<D) $(@D)
$(OUT)/keybox_app_test: CFLAGS = $(PLAIN) -Ikeybox $(CARD_FLAGS) \
	-DAPP_TEXTS=keybox_texts -DAPP_TEXTS_H='"texts.h"'
$(OUT)/keybox_app_test: keybox_app_test.c keybox/plugin.h $(PARTS) ../md5.c \
	$(wildcard ../../keybox/*.[ch]) ../ui/ui_rect.c ../ui/ui_utf8.c \
	../../testing/texts.c $(OUT)/plugintexts/keybox.h
$(OUT)/text_editor_test: INCLUDED := ../../text_editor.c ../../testing/texts.c
$(OUT)/text_editor_test: CFLAGS += -Wno-pointer-sign -DHAVE_MODERN_PLUGINS
$(OUT)/text_editor_test: text_editor_test.c ../../text_editor.c $(PARTS) \
	../../testing/texts.c $(OUT)/plugintexts/text_editor.h
SHORTCUTS := ../../shortcuts/shortcuts_common.c ../../shortcuts/shortcuts_append.c
$(OUT)/shortcuts_test: INCLUDED := $(SHORTCUTS)
$(OUT)/shortcuts_test: shortcuts_test.c $(SHORTCUTS) $(PARTS)
GOBAN := $(addprefix ../../goban/,util.c board.c sgf_storage.c sgf.c sgf_parse.c \
	sgf_output.c game.c)
$(OUT)/goban_test: INCLUDED := $(GOBAN)
$(OUT)/goban_test: CFLAGS += -Wno-pointer-sign -Wno-implicit-fallthrough \
	-fno-sanitize=nonnull-attribute
$(OUT)/goban_test: goban_test.c $(GOBAN) $(wildcard ../../goban/*.h) $(PARTS)

# One program for each app, as many have a saved_load()
STORE_PARTS := savers_test.c stores/store.h ../ui/ui_saved.c ../ui/ui_saved.h \
	$(PARTS)
PLUGINS := ../..
$(STORES:%=$(OUT)/%_store_test): CFLAGS += -DHAVE_MODERN_PLUGINS
$(STORES:%=$(OUT)/%_store_test): $(OUT)/%_store_test: stores/%.c $(STORE_PARTS)
$(OUT)/cards_store_test: $(PLUGINS)/cards/card_save.c
$(OUT)/tilt_store_test: ../tilt/saved.c
$(OUT)/beat_store_test: $(PLUGINS)/beat/saved.c $(PLUGINS)/beat/rhythm.c
$(OUT)/playerinfo_store_test: $(PLUGINS)/playerinfo/saved.c
$(OUT)/junk_store_test: $(PLUGINS)/playerinfo/junk_list.c
$(OUT)/highscore_store_test: ../highscore.c
$(OUT)/sudoku_store_test: $(PLUGINS)/sudoku/modern/file.c
$(OUT)/clock_store_test: $(PLUGINS)/clockapp/state.c
$(OUT)/match_store_test: $(PLUGINS)/bluetooth/multiplayer/mp_saved.c
$(OUT)/rocktrack_store_test: $(PLUGINS)/rocktrack/xm.c $(PLUGINS)/rocktrack/song.c \
	$(PLUGINS)/rocktrack/synth.c ../../testing/texts.c \
	$(OUT)/plugintexts/rocktrack.h
$(OUT)/rocktrack_store_test: CFLAGS += -DAPP_TEXTS=rocktrack_texts \
	-DAPP_TEXTS_H='"plugintexts/rocktrack_english.h"'
$(OUT)/tuner_store_test: $(PLUGINS)/tuner/saved.c $(PLUGINS)/tuner/notes.c
$(OUT)/configfile_store_test: ../configfile.c
$(OUT)/authenticator_store_test: $(PLUGINS)/authenticator/view_state.c
$(OUT)/reader_test: INCLUDED := ../../reader/reader_storage.c
$(OUT)/reader_test: reader_test.c ../../reader/reader_storage.c \
	../../reader/reader_storage.h ../../reader/reader_io.h $(PARTS)

$(CORE_OBJ): $(OUT)/core/%.o: $(FIRMWARE)/common/%.c core.h
	@mkdir -p $(dir $@)
	$(CC) $(filter-out -W% -fsan%,$(CFLAGS)) -w -c $< -o $@
