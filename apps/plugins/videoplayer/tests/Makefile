# SPDX-License-Identifier: GPL-2.0-or-later
# Where pictures go on the screens there are, two of them with a palette:
# ../../testing/tests.make says how to run this
SCREENS := 240x320 240x296 128x160 240x320-32 240x320-16
TESTS :=
include ../../testing/tests.make

CFLAGS += -O2 -Ihost -I..

PROGRAMS := $(SCREENS:%=$(OUT)/picture_test-%)

test: $(SCREENS:%=run-picture_test-%)
fuzz: $(SCREENS:%=fuzz-picture_test-%)

$(PROGRAMS): size = $(subst x, ,$(word 2,$(subst -, ,$(notdir $@))))
$(PROGRAMS): colours = $(word 3,$(subst -, ,$(notdir $@)))
$(PROGRAMS): CFLAGS += -DLCD_WIDTH=$(word 1,$(size)) \
	-DLCD_HEIGHT=$(word 2,$(size)) \
	$(if $(filter 320,$(word 2,$(size))),-DHAVE_TOUCHSCREEN) \
	$(if $(colours),-DHAVE_LCD_PALETTE -DLCD_PALETTE_COLORS=$(colours))
# picture_test.c includes video.c
$(PROGRAMS): picture_test.c ../video.c host/plugin.h $(HEADERS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $< -o $@

# The demuxers, on files of your own:
#     make files FILES="/path/a.avi /path/b.mkv"
DEMUXERS := demux.c avi.c mkv.c mp4.c mpg.c
$(OUT)/demux_test: CFLAGS += -DHAVE_VIDEOPLAYER_MPG -DLCD_WIDTH=240 \
	-DLCD_HEIGHT=320
$(OUT)/demux_test: demux_test.c $(DEMUXERS:%=../%) host/plugin.h $(HEADERS)
	$(build_program)

.PHONY: files
files: $(OUT)/demux_test
	$< $(abspath $(FILES))

# MPEG video, decoded, on files of your own (whose time codes run):
#     make mpeg FILES="/path/a.mpg /path/b.m2v"
LIBMPEG2 := $(addprefix ../../mpegplayer/libmpeg2/, decode.c header.c idct.c \
	motion_comp.c motion_comp_c.c slice.c)
# (the library shifts negative numbers and reads words anywhere)
$(OUT)/mpeg_test: CFLAGS += -DHAVE_VIDEOPLAYER_MPG -DLCD_WIDTH=240 \
	-DLCD_HEIGHT=320 -I../.. -I../../mpegplayer/libmpeg2 -fgnu89-inline \
	-DMPEG2_CHUNK_SIZE=8192 -DMPEG2_420_ONLY \
	-include config.h -fno-sanitize=shift,alignment \
	-Wno-implicit-fallthrough -Wno-unused-parameter -Wno-sign-compare
$(OUT)/mpeg_test: mpeg_test.c ../mpeg.c $(DEMUXERS:%=../%) $(LIBMPEG2) \
	host/plugin.h host/config.h $(HEADERS)
	$(build_program)

.PHONY: mpeg
mpeg: $(OUT)/mpeg_test
	$< $(abspath $(FILES))
