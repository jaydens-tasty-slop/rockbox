#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

READERSRCDIR := $(APPSDIR)/plugins/reader
READERBUILDDIR := $(BUILDDIR)/apps/plugins/reader

ROCKS += $(READERBUILDDIR)/reader.rock

READER_SRC := $(call preprocess, $(READERSRCDIR)/SOURCES)
READER_OBJ := $(call c2obj, $(READER_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(READER_SRC)

$(READERBUILDDIR)/reader.rock: $(READER_OBJ)

$(READERBUILDDIR)/%.o: $(READERSRCDIR)/%.c $(READERSRCDIR)/reader.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
