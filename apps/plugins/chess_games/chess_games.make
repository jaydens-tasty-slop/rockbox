#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# Chess Games: a viewer for PGN files

CHESSGAMESSRCDIR := $(APPSDIR)/plugins/chess_games
CHESSGAMESBUILDDIR := $(BUILDDIR)/apps/plugins/chess_games

ROCKS += $(CHESSGAMESBUILDDIR)/chess_games.rock

CHESSGAMES_SRC := $(call preprocess, $(CHESSGAMESSRCDIR)/SOURCES)
CHESSGAMES_OBJ := $(call c2obj, $(CHESSGAMES_SRC))

# the rules and the pieces are those of the game (bluetooth.make), the screens
# those of all the viewers (game_records.make)
CHESSGAMES_OBJ += $(GAMERECORDS_OBJ) \
	$(addprefix $(BUILDDIR)/apps/plugins/bluetooth/chess/, \
	chess_model.o chess_pieces.o san.o)

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(CHESSGAMES_SRC)

$(CHESSGAMESBUILDDIR)/chess_games.rock: $(CHESSGAMES_OBJ)

$(CHESSGAMESBUILDDIR)/%.o: $(CHESSGAMESSRCDIR)/%.c $(CHESSGAMESSRCDIR)/chess_games.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
