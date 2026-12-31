#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

CLOCKAPPSRCDIR := $(APPSDIR)/plugins/clockapp
CLOCKAPPBUILDDIR := $(BUILDDIR)/apps/plugins/clockapp

ROCKS += $(CLOCKAPPBUILDDIR)/clock.rock

CLOCKAPP_SRC := $(call preprocess, $(CLOCKAPPSRCDIR)/SOURCES)
CLOCKAPP_OBJ := $(call c2obj, $(CLOCKAPP_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(CLOCKAPP_SRC)

$(CLOCKAPPBUILDDIR)/clock.rock: $(CLOCKAPP_OBJ)

$(CLOCKAPPBUILDDIR)/%.o: $(CLOCKAPPSRCDIR)/%.c $(CLOCKAPPSRCDIR)/clockapp.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
