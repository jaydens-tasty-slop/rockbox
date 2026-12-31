#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

AMBIENTSRCDIR := $(APPSDIR)/plugins/ambient
AMBIENTBUILDDIR := $(BUILDDIR)/apps/plugins/ambient

ROCKS += $(AMBIENTBUILDDIR)/lamp.rock

AMBIENT_SRC := $(call preprocess, $(AMBIENTSRCDIR)/SOURCES)
AMBIENT_OBJ := $(call c2obj, $(AMBIENT_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(AMBIENT_SRC)

# they run for every frame: speed before size
$(AMBIENTBUILDDIR)/canvas.o $(AMBIENTBUILDDIR)/motion.o: PLUGINFLAGS += -O2

$(AMBIENTBUILDDIR)/lamp.rock: $(AMBIENT_OBJ)

$(AMBIENTBUILDDIR)/%.o: $(AMBIENTSRCDIR)/%.c $(AMBIENTSRCDIR)/ambient.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
