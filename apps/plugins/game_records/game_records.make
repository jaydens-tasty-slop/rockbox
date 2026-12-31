#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# What the viewers of recorded games share: chess_games, go_games. No plugin.

GAMERECORDSSRCDIR := $(APPSDIR)/plugins/game_records
GAMERECORDSBUILDDIR := $(BUILDDIR)/apps/plugins/game_records

GAMERECORDS_SRC := $(call preprocess, $(GAMERECORDSSRCDIR)/SOURCES)
# with the board of the games of two (bluetooth.make)
GAMERECORDS_OBJ := $(call c2obj, $(GAMERECORDS_SRC)) \
	$(BUILDDIR)/apps/plugins/bluetooth/multiplayer/mp_board.o

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(GAMERECORDS_SRC)

$(GAMERECORDSBUILDDIR)/%.o: $(GAMERECORDSSRCDIR)/%.c $(GAMERECORDSSRCDIR)/game_records.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
