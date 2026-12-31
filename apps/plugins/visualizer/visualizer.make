#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

VISUALIZERSRCDIR := $(APPSDIR)/plugins/visualizer
VISUALIZERBUILDDIR := $(BUILDDIR)/apps/plugins/visualizer

ROCKS += $(VISUALIZERBUILDDIR)/visualizer.rock

VISUALIZER_SRC := $(call preprocess, $(VISUALIZERSRCDIR)/SOURCES)
VISUALIZER_OBJ := $(call c2obj, $(VISUALIZER_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(VISUALIZER_SRC)

# the transform runs for every frame: speed before size
$(VISUALIZERBUILDDIR)/fft.o: PLUGINFLAGS += -O2

$(VISUALIZERBUILDDIR)/visualizer.rock: $(VISUALIZER_OBJ)

$(VISUALIZERBUILDDIR)/%.o: $(VISUALIZERSRCDIR)/%.c $(VISUALIZERSRCDIR)/visualizer.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
