#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

WAVEVIEWSRCDIR := $(APPSDIR)/plugins/waveview
WAVEVIEWBUILDDIR := $(BUILDDIR)/apps/plugins/waveview

ROCKS += $(WAVEVIEWBUILDDIR)/wavview.rock

WAVEVIEW_SRC := $(call preprocess, $(WAVEVIEWSRCDIR)/SOURCES)
WAVEVIEW_OBJ := $(call c2obj, $(WAVEVIEW_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(WAVEVIEW_SRC)

$(WAVEVIEWBUILDDIR)/wavview.rock: $(WAVEVIEW_OBJ)

$(WAVEVIEWBUILDDIR)/%.o: $(WAVEVIEWSRCDIR)/%.c $(WAVEVIEWSRCDIR)/waveview.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
