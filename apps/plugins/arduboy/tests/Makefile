# SPDX-License-Identifier: GPL-2.0-or-later
# The Arduboy games played with random keys, and what the shared drawing
# functions do at and beyond the edges: ../../testing/ported_games.make
FAMILY := arduboy
include ../../testing/ported_games.make
include $(HERE)/arduboy.make
GAMES := $(ARDUBOY_GAMES)

# host.cpp has its own new and delete
LAYER := $(filter-out %/ab_cxx.cpp,$(ARDUBOY_LIB_CPP))
sources = $(LAYER) $(HERE)/tests/host.cpp $(addprefix $(HERE)/$(1)/,$(filter-out %ab_new.cpp,$(ARDUBOY_$(1)_SRC)))
data = $(addprefix $(HERE)/,$(firstword $(shell sed -n 's|^\($(1)/[^ ]*\.bin\) .*|\1|p' $(HERE)/CARDFILES)))
$(foreach g,$(GAMES),$(eval $(call game_rules,$(g),$(call sources,$(g)),\
	$(ARDUBOY_CXXFLAGS) -I$(HERE)/$(g),$(call data,$(g)))))

test: $(OUT)/draw_test
	cd $(OUT) && ./draw_test

$(OUT)/draw_test: draw_test.cpp host.cpp ../../testing/ported_games.h $(LAYER) $(ARDUBOY_HEADERS)
	@mkdir -p $(OUT)
	$(CXX) $(ARDUBOY_CXXFLAGS) -fno-sanitize-recover=all $< $(LAYER) -lm -o $@
