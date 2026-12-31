# SPDX-License-Identifier: GPL-2.0-or-later
# The Gamebuino META games played with random keys: see
# ../../testing/ported_games.make
FAMILY := gamebuino
include ../../testing/ported_games.make
include $(HERE)/gamebuino.make
GAMES := $(GAMEBUINO_GAMES)

# A screen, for the games that lay themselves out
GAMEBUINO_CXXFLAGS += -DLCD_WIDTH=128 -DLCD_HEIGHT=160

# host.cpp comes first, and its gb_alloc() is the one that counts
LINKFLAGS += -Wl,--allow-multiple-definition
sources = $(HERE)/tests/host.cpp $(GAMEBUINO_LIB_CPP) $(addprefix $(HERE)/$(1)/,$(GAMEBUINO_$(1)_SRC))
$(foreach g,$(GAMES),$(eval $(call game_rules,$(g),$(call sources,$(g)),\
	$(GAMEBUINO_CXXFLAGS) -I$(HERE)/$(g),$(HERE)/$(g))))
