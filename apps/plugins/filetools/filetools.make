#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# Three plugins: Properties, Find Files and Playing Time, which the core opens
# by a name of its own.

FILETOOLSSRCDIR := $(APPSDIR)/plugins/filetools
FILETOOLSBUILDDIR := $(BUILDDIR)/apps/plugins/filetools

FILETOOLS_SRC := $(call preprocess, $(FILETOOLSSRCDIR)/SOURCES)

# SOURCES has the main files of those this player gets
ROCKS += $(FILETOOLSBUILDDIR)/search.rock \
	$(patsubst $(FILETOOLSSRCDIR)/%.c,$(FILETOOLSBUILDDIR)/%.rock,\
	$(filter %/properties.c %/playing_time.c,$(FILETOOLS_SRC)))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(FILETOOLS_SRC)

filetools_obj = $(1:%=$(FILETOOLSBUILDDIR)/%.o)

FILETOOLS_COMMON := core_ui file_kind numbers paths playlist_file rows work

$(FILETOOLSBUILDDIR)/search.rock: $(call filetools_obj, find_files \
	screen_pick_folder screen_results finder folder_names results \
	save_results text_match open_file $(FILETOOLS_COMMON))

$(FILETOOLSBUILDDIR)/properties.rock: $(call filetools_obj, properties \
	screen_file screen_folder screen_checksum screen_check_list \
	screen_play_time play_time folder_count largest hash hash_list \
	tag_summary cover song facts $(FILETOOLS_COMMON))

$(FILETOOLSBUILDDIR)/playing_time.rock: $(call filetools_obj, playing_time \
	screen_play_time play_time song facts $(FILETOOLS_COMMON))

$(FILETOOLSBUILDDIR)/%.o: $(FILETOOLSSRCDIR)/%.c $(FILETOOLSSRCDIR)/filetools.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
