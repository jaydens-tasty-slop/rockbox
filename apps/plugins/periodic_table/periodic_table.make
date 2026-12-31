#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

PERIODICTABLESRCDIR := $(APPSDIR)/plugins/periodic_table
PERIODICTABLEBUILDDIR := $(BUILDDIR)/apps/plugins/periodic_table

ROCKS += $(PERIODICTABLEBUILDDIR)/periodic_table.rock

PERIODICTABLE_SRC := $(call preprocess, $(PERIODICTABLESRCDIR)/SOURCES)
PERIODICTABLE_OBJ := $(call c2obj, $(PERIODICTABLE_SRC))

# capitals and accents make no difference, as in Find Files (filetools.make)
PERIODICTABLE_OBJ += $(BUILDDIR)/apps/plugins/filetools/text_match.o

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(PERIODICTABLE_SRC)

$(PERIODICTABLEBUILDDIR)/periodic_table.rock: $(PERIODICTABLE_OBJ)

$(PERIODICTABLEBUILDDIR)/%.o: $(PERIODICTABLESRCDIR)/%.c $(PERIODICTABLESRCDIR)/periodic_table.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
