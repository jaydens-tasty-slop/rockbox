#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

PLAYERINFOSRCDIR := $(APPSDIR)/plugins/playerinfo
PLAYERINFOBUILDDIR := $(BUILDDIR)/apps/plugins/playerinfo

ROCKS += $(PLAYERINFOBUILDDIR)/playerinfo.rock

PLAYERINFO_SRC := $(call preprocess, $(PLAYERINFOSRCDIR)/SOURCES)
PLAYERINFO_OBJ := $(call c2obj, $(PLAYERINFO_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(PLAYERINFO_SRC)

$(PLAYERINFOBUILDDIR)/playerinfo.rock: $(PLAYERINFO_OBJ)

$(PLAYERINFOBUILDDIR)/%.o: $(PLAYERINFOSRCDIR)/%.c $(PLAYERINFOSRCDIR)/playerinfo.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
