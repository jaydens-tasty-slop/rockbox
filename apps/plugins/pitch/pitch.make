#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

PITCHAPPSRCDIR := $(APPSDIR)/plugins/pitch
PITCHAPPBUILDDIR := $(BUILDDIR)/apps/plugins/pitch

ROCKS += $(PITCHAPPBUILDDIR)/pitch_screen.rock

PITCHAPP_SRC := $(call preprocess, $(PITCHAPPSRCDIR)/SOURCES)
PITCHAPP_OBJ := $(call c2obj, $(PITCHAPP_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(PITCHAPP_SRC)

$(PITCHAPPBUILDDIR)/pitch_screen.rock: $(PITCHAPP_OBJ)

$(PITCHAPPBUILDDIR)/%.o: $(PITCHAPPSRCDIR)/%.c $(PITCHAPPSRCDIR)/pitch.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
