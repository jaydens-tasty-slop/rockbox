#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# Go Games: a viewer for SGF files

GOGAMESSRCDIR := $(APPSDIR)/plugins/go_games
GOGAMESBUILDDIR := $(BUILDDIR)/apps/plugins/go_games

ROCKS += $(GOGAMESBUILDDIR)/go_games.rock

GOGAMES_SRC := $(call preprocess, $(GOGAMESSRCDIR)/SOURCES)
GOGAMES_OBJ := $(call c2obj, $(GOGAMES_SRC))

# the screens are those of all the viewers (game_records.make)
GOGAMES_OBJ += $(GAMERECORDS_OBJ)

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(GOGAMES_SRC)

$(GOGAMESBUILDDIR)/go_games.rock: $(GOGAMES_OBJ)

$(GOGAMESBUILDDIR)/%.o: $(GOGAMESSRCDIR)/%.c $(GOGAMESSRCDIR)/go_games.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
