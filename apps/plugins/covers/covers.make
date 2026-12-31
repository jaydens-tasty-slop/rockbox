#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

COVERSSRCDIR := $(APPSDIR)/plugins/covers
COVERSBUILDDIR := $(BUILDDIR)/apps/plugins/covers

ROCKS += $(COVERSBUILDDIR)/covers.rock

COVERS_SRC := $(call preprocess, $(COVERSSRCDIR)/SOURCES)
COVERS_OBJ := $(call c2obj, $(COVERS_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(COVERS_SRC)

$(COVERSBUILDDIR)/covers.rock: $(COVERS_OBJ)

$(COVERSBUILDDIR)/%.o: $(COVERSSRCDIR)/%.c $(COVERSSRCDIR)/covers.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
