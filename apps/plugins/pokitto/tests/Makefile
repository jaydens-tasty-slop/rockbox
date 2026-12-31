# SPDX-License-Identifier: GPL-2.0-or-later
# The Pokitto games played with random keys: see ../../testing/ported_games.make.
# The data of most is made from their sources, in POKITTO_UPSTREAM as in Rockbox's
# build; without those they run without it.
FAMILY := pokitto
include ../../testing/ported_games.make
include $(HERE)/pokitto.make
GAMES := $(POKITTO_GAMES)

# host.cpp has its own new, and the PC the rest of pk_libc.cpp
LAYER := $(filter-out %/pk_libc.cpp,$(POKITTO_LIB_CPP)) $(HERE)/tests/host.cpp
sources = $(LAYER) $(addprefix $(HERE)/lib/,$(POKITTO_$(1)_LIBS)) \
	$(addprefix $(HERE)/$(1)/,$(POKITTO_$(1)_SRC) $(POKITTO_$(1)_CSRC))
$(foreach g,$(GAMES),$(eval $(call game_rules,$(g),$(call sources,$(g)),\
	$(POKITTO_CXXFLAGS) -I$(HERE)/$(g),$(OUT)/$(g)/data)))

$(GAMES:%=play-%): play-%: $(OUT)/%/data
$(OUT)/%/data:
	@mkdir -p $@
	@if [ ! -f $(HERE)/tools/$*_data.py ]; then :; \
	elif [ -d $(POKITTO_UPSTREAM)/$(POKITTO_$*_UPSTREAM) ]; then \
	  python3 -I $(HERE)/tools/$*_data.py $(POKITTO_UPSTREAM)/$(POKITTO_$*_UPSTREAM) $@/ > $@.txt; \
	else echo "$*: no $(POKITTO_UPSTREAM)/$(POKITTO_$*_UPSTREAM), so without its data"; fi
