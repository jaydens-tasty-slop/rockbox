#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

BEATSRCDIR := $(APPSDIR)/plugins/beat
BEATBUILDDIR := $(BUILDDIR)/apps/plugins/beat

ROCKS += $(BEATBUILDDIR)/metronome.rock

BEAT_SRC := $(call preprocess, $(BEATSRCDIR)/SOURCES)
BEAT_OBJ := $(call c2obj, $(BEAT_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(BEAT_SRC)

$(BEATBUILDDIR)/metronome.rock: $(BEAT_OBJ)

$(BEATBUILDDIR)/%.o: $(BEATSRCDIR)/%.c $(BEATSRCDIR)/beat.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
