#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

NOTESSRCDIR := $(APPSDIR)/plugins/notes
NOTESBUILDDIR := $(BUILDDIR)/apps/plugins/notes

ROCKS += $(NOTESBUILDDIR)/notes.rock

NOTES_SRC := $(call preprocess, $(NOTESSRCDIR)/SOURCES)
NOTES_OBJ := $(call c2obj, $(NOTES_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(NOTES_SRC)

$(NOTESBUILDDIR)/notes.rock: $(NOTES_OBJ)

$(NOTESBUILDDIR)/%.o: $(NOTESSRCDIR)/%.c $(NOTESSRCDIR)/notes.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
