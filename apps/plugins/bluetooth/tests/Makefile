# SPDX-License-Identifier: GPL-2.0-or-later
# The link, the session and the games for two, without a simulator:
# ../../testing/tests.make says how to run this
TESTS := link_test session_test note_test sea_test well_test field_test \
	talkie_sound_test talkie_talk_test talkie_jitter_test \
	checkers_test go_test go_ai_test chess_test pong_test
BT_TESTS := link_bt_test session_bt_test
TESTS += $(BT_TESTS) air_test stranger_test calls_test
include ../../testing/tests.make

ROOT := ../../../..
LINK := $(ROOT)/firmware/target/hosted/sdl/player-link-sdl.c
CFLAGS += -D__CONFIG_H__ -DHAVE_PLAYER_LINK -DMP_NATIVE_TEST \
	-DGIVE_UP_MS=3000 -I$(ROOT)/firmware/export -I../multiplayer -I../talkie
HEADERS += $(wildcard ../*/*.h) $(ROOT)/firmware/export/player_link.h

$(OUT)/link_test: $(LINK)
$(OUT)/session_test: $(LINK) ../multiplayer/mp_session.c
$(OUT)/note_test: ../rocktochat/note.c
$(OUT)/sea_test: ../broadside/sea.c
$(OUT)/well_test: ../blockduel/well.c ../blockduel/well_computer.c
$(OUT)/field_test: ../ribbons/field.c ../ribbons/field_computer.c
$(OUT)/talkie_sound_test: $(addprefix ../talkie/,adpcm.c packet.c resample.c)
$(OUT)/talkie_talk_test: $(addprefix ../talkie/,talk.c voice.c)
$(OUT)/talkie_jitter_test: $(addprefix ../talkie/,jitter.c packet.c adpcm.c)
$(OUT)/checkers_test: ../checkers/checkers_model.c
$(OUT)/go_test: ../go/go_model.c
$(OUT)/go_ai_test: ../go/go_ai.c ../go/go_model.c
$(OUT)/chess_test: ../chess/chess_model.c
$(OUT)/pong_test: ../pong/pong_model.c
$(filter-out $(BT_TESTS:%=$(OUT)/%) $(OUT)/air_test $(OUT)/stranger_test \
	$(OUT)/calls_test,$(TESTS:%=$(OUT)/%)): $(OUT)/%: %.c $(HEADERS)

# The link and the session again over player-link-bt.c, with bt_link_fake.c
# as its stack
$(OUT)/sim_link.o: $(LINK) $(HEADERS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Dplayer_link=sim_link -c -o $@ $<
$(OUT)/link_bt_test: link_test.c
$(OUT)/session_bt_test: session_test.c ../multiplayer/mp_session.c
$(BT_TESTS:%=$(OUT)/%): $(ROOT)/firmware/player-link-bt.c bt_link_fake.c \
	$(OUT)/sim_link.o $(HEADERS)
$(BT_TESTS:%=$(OUT)/%): CFLAGS += -DPLAYER_LINK_NATIVE_TEST \
	-DFINDS_OWN_SERVICE_ONLY -I. -I$(ROOT)/firmware/include -pthread

# What comes from the air, through both files of the firmware's side
$(OUT)/air_test: INCLUDED := $(ROOT)/firmware/bluetooth/link.c \
	$(ROOT)/firmware/player-link-bt.c
$(OUT)/air_test: air_test.c $(ROOT)/firmware/bluetooth/link.c \
	$(ROOT)/firmware/player-link-bt.c $(HEADERS) \
	$(ROOT)/firmware/bluetooth/bt.h $(ROOT)/firmware/export/bt_link.h
$(OUT)/air_test: CFLAGS += -DPLAYER_LINK_NATIVE_TEST -DHAVE_BLUETOOTH \
	-DHAVE_BT_LINK -I. -I$(ROOT)/firmware/include \
	-I$(ROOT)/firmware/kernel/include -pthread

# Devices that connect, to the stack's lower half
STACK := $(ROOT)/firmware/bluetooth
$(OUT)/stranger_test: stranger_test.c stack_host.h $(STACK)/hci.c \
	$(STACK)/l2cap.c $(STACK)/hid.c $(STACK)/bt.h
$(OUT)/calls_test: calls_test.c stack_host.h $(STACK)/hci.c \
	$(STACK)/avdtp.c $(STACK)/hid.c $(STACK)/bt.h
$(OUT)/stranger_test $(OUT)/calls_test: CFLAGS := -include stack_host.h -DHAVE_BLUETOOTH \
	-DHAVE_BLUETOOTH_HID -I$(STACK) $(CFLAGS) -I. \
	-I$(ROOT)/firmware/include -I$(ROOT)/firmware/kernel/include \
	-Wno-unused-parameter
