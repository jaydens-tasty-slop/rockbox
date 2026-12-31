#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

TUNERSRCDIR := $(APPSDIR)/plugins/tuner
TUNERBUILDDIR := $(BUILDDIR)/apps/plugins/tuner

ROCKS += $(TUNERBUILDDIR)/tuner.rock

TUNER_SRC := $(call preprocess, $(TUNERSRCDIR)/SOURCES)
TUNER_OBJ := $(call c2obj, $(TUNER_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(TUNER_SRC)

$(TUNERBUILDDIR)/tuner.rock: $(TUNER_OBJ)

$(TUNERBUILDDIR)/%.o: $(TUNERSRCDIR)/%.c $(TUNERSRCDIR)/tuner.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
