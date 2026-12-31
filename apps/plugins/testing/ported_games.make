# SPDX-License-Identifier: GPL-2.0-or-later
# What the tests/Makefile of arduboy, cgl, gamebuino and pokitto share: each
# game built for this PC, with its own flags and address checks, on a stand-in
# for the Rockbox side (tests/host.*), and played with random keys:
#
#     make -C apps/plugins/arduboy/tests fuzz SECONDS=60               each game
#     make -C apps/plugins/arduboy/tests fuzz SECONDS=60 GAMES="helii"  this one
#
# A write outside its variable or a crash fails; reads are listed. Nothing is
# written outside OUT. Before including this, a Makefile names its FAMILY; after
# it, the GAMES and what each is made of.
ROOTDIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../../..)
APPSDIR := $(ROOTDIR)/apps
BUILDDIR := /nowhere
HERE := $(APPSDIR)/plugins/$(FAMILY)
OUT ?= /tmp/rockbox-plugin-tests/$(FAMILY)
override OUT := $(abspath $(OUT))
SECONDS ?= 60
CXX ?= g++
PLAY := python3 $(APPSDIR)/plugins/testing/ported_games.py

# The family's makefile (arduboy.make, ...) adds its own flags to these. 32 bits
# as on the players, whose float maths is not wider than its types either.
PLUGINFLAGS := -m32 -msse2 -mfpmath=sse -funsigned-char -O1 -g -w -DPLUGIN -DROCKBOX -D_GNU_SOURCE \
	-fno-omit-frame-pointer -fno-delete-null-pointer-checks \
	-fsanitize=address,bounds -fsanitize-recover=all \
	-I$(APPSDIR)/plugins/testing/host -I$(APPSDIR)/plugins
LINKFLAGS := -m32 -fsanitize=address,bounds

# Rockbox's make functions that those files call; their own rules stay unused
c2obj = $(addprefix $(BUILDDIR)/,$(notdir $(addsuffix .o,$(1))))
preprocess = $(shell sed -n '/^[^\#]*\.c/p' $(1) | sed 's|^|$(dir $(1))|')

.DEFAULT_GOAL := fuzz
.PHONY: fuzz test games play_all
fuzz: play_all
games:
	@echo $(GAMES)
.SECONDEXPANSION:
play_all: $$(addprefix play-,$$(GAMES))

# $(call object,GAME,SOURCE): each game has its objects, also of the layer
object = $(OUT)/$(1)/$(subst /,_,$(patsubst $(HERE)/%,%,$(2))).o

# $(call game_rules,GAME,SOURCES,FLAGS,DATA DIRECTORY)
define game_rules
$(foreach s,$(sort $(2)),$(eval $(call object,$(1),$(s)): $(s) ; \
	@mkdir -p $$(@D) && $(CXX) $(if $(filter %.c,$(s)),-x c) $(3) -MMD -MP -c $$< -o $$@))
$(OUT)/$(1)/game: $(foreach s,$(filter $(HERE)/tests/%,$(2)) $(filter-out $(HERE)/tests/%,$(sort $(2))),$(call object,$(1),$(s)))
	@$(CXX) $(LINKFLAGS) $$^ -lm -o $$@
.PHONY: play-$(1)
play-$(1): $(OUT)/$(1)/game
	@$(PLAY) $(1) $$< $(SECONDS) $(4)
-include $(foreach s,$(sort $(2)),$(patsubst %.o,%.d,$(call object,$(1),$(s))))
endef
