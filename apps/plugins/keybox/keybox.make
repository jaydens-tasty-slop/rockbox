#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

KEYBOXSRCDIR := $(APPSDIR)/plugins/keybox
KEYBOXBUILDDIR := $(BUILDDIR)/apps/plugins/keybox

ROCKS += $(KEYBOXBUILDDIR)/keybox.rock

KEYBOX_SRC := $(call preprocess, $(KEYBOXSRCDIR)/SOURCES)
KEYBOX_OBJ := $(call c2obj, $(KEYBOX_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(KEYBOX_SRC)

$(KEYBOXBUILDDIR)/keybox.rock: $(KEYBOX_OBJ)

$(KEYBOXBUILDDIR)/%.o: $(KEYBOXSRCDIR)/%.c $(KEYBOXSRCDIR)/keybox.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
