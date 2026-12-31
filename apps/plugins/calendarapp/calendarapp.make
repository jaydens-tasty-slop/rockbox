#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

CALENDARAPPSRCDIR := $(APPSDIR)/plugins/calendarapp
CALENDARAPPBUILDDIR := $(BUILDDIR)/apps/plugins/calendarapp

ROCKS += $(CALENDARAPPBUILDDIR)/calendar.rock

CALENDARAPP_SRC := $(call preprocess, $(CALENDARAPPSRCDIR)/SOURCES)
CALENDARAPP_OBJ := $(call c2obj, $(CALENDARAPP_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(CALENDARAPP_SRC)

$(CALENDARAPPBUILDDIR)/calendar.rock: $(CALENDARAPP_OBJ)

$(CALENDARAPPBUILDDIR)/%.o: $(CALENDARAPPSRCDIR)/%.c $(CALENDARAPPSRCDIR)/calendarapp.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
