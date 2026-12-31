#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

CALCSRCDIR := $(APPSDIR)/plugins/calc
CALCBUILDDIR := $(BUILDDIR)/apps/plugins/calc

ROCKS += $(CALCBUILDDIR)/calculator.rock

CALC_SRC := $(call preprocess, $(CALCSRCDIR)/SOURCES)
CALC_OBJ := $(call c2obj, $(CALC_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(CALC_SRC)

$(CALCBUILDDIR)/calculator.rock: $(CALC_OBJ)

$(CALCBUILDDIR)/%.o: $(CALCSRCDIR)/%.c $(CALCSRCDIR)/calc.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
