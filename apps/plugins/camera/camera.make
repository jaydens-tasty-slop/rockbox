#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

CAMERASRCDIR := $(APPSDIR)/plugins/camera
CAMERABUILDDIR := $(BUILDDIR)/apps/plugins/camera

# a small plugin that starts the app, and the app, an overlay: arena.h
ROCKS += $(CAMERABUILDDIR)/start/camera.rock

CAMERA_SRC := $(call preprocess, $(CAMERASRCDIR)/SOURCES)
CAMERA_OBJ := $(call c2obj, $(CAMERA_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(CAMERA_SRC) $(CAMERASRCDIR)/start/start.c

$(CAMERABUILDDIR)/start/camera.rock: $(CAMERABUILDDIR)/start/start.o

include $(APPSDIR)/plugins/lib/overlay.make
$(eval $(call overlay_rules,$(CAMERABUILDDIR)/camera,$(CAMERA_OBJ)))

$(CAMERABUILDDIR)/%.o: $(CAMERASRCDIR)/%.c $(CAMERASRCDIR)/camera.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(CAMERASRCDIR) $(PLUGINFLAGS) -c $< -o $@
