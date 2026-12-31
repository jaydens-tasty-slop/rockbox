#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# Apps for players with a motion sensor. Each has a directory of its own and
# is built with the files in common/. What asks the sensor is in lib/tilt/, for
# other apps too.

TILTSRCDIR := $(APPSDIR)/plugins/tilt
TILTBUILDDIR := $(BUILDDIR)/apps/plugins/tilt

TILT_APPS := dewpoint marbletray canyonkite sandpicture spiritlevel

TILT_ROCKS := $(foreach app,$(TILT_APPS),$(TILTBUILDDIR)/$(app)/$(app).rock)
ROCKS += $(TILT_ROCKS)

TILT_SRC := $(call preprocess, $(TILTSRCDIR)/SOURCES)
TILT_OBJ := $(call c2obj, $(TILT_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(TILT_SRC)

$(foreach app,$(TILT_APPS),$(eval $(TILTBUILDDIR)/$(app)/$(app).rock: \
	$(filter $(TILTBUILDDIR)/common/% $(TILTBUILDDIR)/$(app)/%,$(TILT_OBJ))))

# drawing pixel by pixel, for a frame in every step
$(TILTBUILDDIR)/canyonkite/view.o: PLUGINFLAGS += -O2

$(TILTBUILDDIR)/%.o: $(TILTSRCDIR)/%.c $(TILTSRCDIR)/tilt.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
