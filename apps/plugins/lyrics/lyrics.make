#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

LYRICSSRCDIR := $(APPSDIR)/plugins/lyrics
LYRICSBUILDDIR := $(BUILDDIR)/apps/plugins/lyrics

# the name of the plugin it replaces: shortcuts and viewers.config have it
ROCKS += $(LYRICSBUILDDIR)/lrcplayer.rock

LYRICS_SRC := $(call preprocess, $(LYRICSSRCDIR)/SOURCES)
LYRICS_OBJ := $(call c2obj, $(LYRICS_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(LYRICS_SRC)

# every pixel of the text goes through it: speed before size
$(LYRICSBUILDDIR)/text_row.o: PLUGINFLAGS += -O2

$(LYRICSBUILDDIR)/lrcplayer.rock: $(LYRICS_OBJ)

$(LYRICSBUILDDIR)/%.o: $(LYRICSSRCDIR)/%.c $(LYRICSSRCDIR)/lyrics.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
