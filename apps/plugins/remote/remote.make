#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

REMOTESRCDIR := $(APPSDIR)/plugins/remote
REMOTEBUILDDIR := $(BUILDDIR)/apps/plugins/remote

REMOTE_SRC := $(call preprocess, $(REMOTESRCDIR)/SOURCES)
REMOTE_OBJ := $(call c2obj, $(REMOTE_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(REMOTE_SRC)

# also in the clicker (../bluetooth)
REMOTE_PAGES_OBJ := $(addprefix $(REMOTEBUILDDIR)/, pages.o touchpad.o reports.o)

ifneq ($(filter %/remote_control.c, $(REMOTE_SRC)),)
ROCKS += $(REMOTEBUILDDIR)/remote_control.rock
endif
$(REMOTEBUILDDIR)/remote_control.rock: $(REMOTE_OBJ)

$(REMOTEBUILDDIR)/%.o: $(REMOTESRCDIR)/%.c $(REMOTESRCDIR)/remote.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
