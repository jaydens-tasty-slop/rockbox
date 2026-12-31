#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# Dice and the Scoreboard. Each is its own files, which begin with its name,
# and the shared ones.

TABLETOPSRCDIR := $(APPSDIR)/plugins/tabletop
TABLETOPBUILDDIR := $(BUILDDIR)/apps/plugins/tabletop

TABLETOP_DICE := $(TABLETOPBUILDDIR)/dice.rock
TABLETOP_SCORER := $(TABLETOPBUILDDIR)/dart_scorer.rock
ROCKS += $(TABLETOP_DICE) $(TABLETOP_SCORER)

TABLETOP_SRC := $(call preprocess, $(TABLETOPSRCDIR)/SOURCES)
TABLETOP_OBJ := $(call c2obj, $(TABLETOP_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(TABLETOP_SRC)

$(TABLETOP_DICE): $(filter-out $(TABLETOPBUILDDIR)/score%, $(TABLETOP_OBJ))
$(TABLETOP_SCORER): $(filter-out $(TABLETOPBUILDDIR)/dice%, $(TABLETOP_OBJ))

# drawing pixel by pixel, for every frame of a roll
$(TABLETOPBUILDDIR)/dice_polygon.o: PLUGINFLAGS += -O2

# (not in OTHER_SRC, so its headers are named here)
$(TABLETOPBUILDDIR)/%.o: $(TABLETOPSRCDIR)/%.c $(TABLETOPSRCDIR)/tabletop.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
