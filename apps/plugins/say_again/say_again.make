#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

SAYAGAINSRCDIR := $(APPSDIR)/plugins/say_again
SAYAGAINBUILDDIR := $(BUILDDIR)/apps/plugins/say_again

ROCKS += $(SAYAGAINBUILDDIR)/say_again.rock

SAYAGAIN_SRC := $(call preprocess, $(SAYAGAINSRCDIR)/SOURCES)
SAYAGAIN_OBJ := $(call c2obj, $(SAYAGAIN_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(SAYAGAIN_SRC)

$(SAYAGAINBUILDDIR)/say_again.rock: $(SAYAGAIN_OBJ)

$(SAYAGAINBUILDDIR)/%.o: $(SAYAGAINSRCDIR)/%.c $(SAYAGAINSRCDIR)/say_again.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
