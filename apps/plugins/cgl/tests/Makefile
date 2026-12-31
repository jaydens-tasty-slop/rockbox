# SPDX-License-Identifier: GPL-2.0-or-later
# The Crisp Game Lib games played with random keys: see
# ../../testing/ported_games.make
FAMILY := cgl
include ../../testing/ported_games.make
include $(HERE)/cgl.make
GAMES := $(foreach g,$(CGL_GAMES),$(lastword $(subst :, ,$(g))))

LAYER := $(filter-out %/cgl.c %/cgl_audio.c %/cgl_touch.c,$(CGL_COMMON)) $(HERE)/tests/host.c
source = $(HERE)/games/game$(firstword $(subst :, ,$(filter %:$(1),$(CGL_GAMES)))).c
$(foreach g,$(GAMES),$(eval $(call game_rules,$(g),$(LAYER) $(call source,$(g)),\
	-I$(HERE)/tests $(PLUGINFLAGS) -std=gnu99 -fsingle-precision-constant)))
