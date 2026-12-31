#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

PUZZLES_SRCDIR = $(APPSDIR)/plugins/puzzles
PUZZLES_OBJDIR = $(BUILDDIR)/apps/plugins/puzzles

PUZZLES_SHARED_SRC = $(call preprocess, $(PUZZLES_SRCDIR)/SOURCES)
PUZZLES_SHARED_OBJ = $(call c2obj, $(PUZZLES_SHARED_SRC))

PUZZLES_GAMES_SRC = $(call preprocess, $(PUZZLES_SRCDIR)/SOURCES.games)
PUZZLES_GAMES_OBJ = $(call c2obj, $(PUZZLES_GAMES_SRC))

PUZZLES_HELP_SRC = $(wildcard $(PUZZLES_SRCDIR)/help/*)
PUZZLES_HELP_OBJ = $(call c2obj, $(PUZZLES_HELP_OBJ))

PUZZLES_SRC = $(PUZZLES_GAMES_SRC) $(PUZZLES_SHARED_SRC) $(PUZZLES_HELP_SRC)
PUZZLES_OBJ = $(call c2obj, $(PUZZLES_SRC))

PUZZLES_ROCKS = $(addprefix $(PUZZLES_OBJDIR)/sgt-, $(notdir $(PUZZLES_GAMES_SRC:.c=.rock)))

OTHER_SRC += $(PUZZLES_SRC)
OTHER_INC += -I$(PUZZLES_SRCDIR)/src -I $(PUZZLES_SRCDIR)

ROCKS += $(PUZZLES_ROCKS)

# The texts of the touch front end. The rules below are for one game, and %
# is its name.
ifneq ($(filter %/touch/games.c, $(PUZZLES_SHARED_SRC)),)
PUZZLES_TEXTS_OBJ = $(PUZZLES_OBJDIR)/texts/%.o
endif

PUZZLES_OPTIMIZE = -O2

ifeq ($(MODELNAME), sansac200v2)
PUZZLES_OPTIMIZE = -Os # tiny plugin buffer
endif

# The games' searches are worth -O2; what only draws, saves and keeps lists is
# half of a game's code, and smaller leaves more memory for the puzzle
ifneq ($(filter %/touch/drawing.c, $(PUZZLES_SHARED_SRC)),)
PUZZLES_SMALL_OBJ = $(filter $(PUZZLES_OBJDIR)/touch/% $(PUZZLES_OBJDIR)/rb% \
	$(addprefix $(PUZZLES_OBJDIR)/src/, midend.o misc.o drawing.o \
	draw-poly.o printing.o tree234.o grid.o), $(PUZZLES_SHARED_OBJ))
endif

ifeq ($(MODELNAME), yp3t28m)
# with -O2 the two largest don't fit
PUZZLES_SMALL_OBJ += $(PUZZLES_SHARED_OBJ) \
	$(addprefix $(PUZZLES_OBJDIR)/src/, solo.o pearl.o)
endif

ifneq ($(filter yp4 m7 d30, $(MODELNAME)),)
# with -O2 its stack and the allocator's tables don't fit beside it
PUZZLES_SMALL_OBJ += $(PUZZLES_OBJDIR)/src/solo.o
endif
ifeq ($(MODELNAME), d30)
$(PUZZLES_OBJDIR)/sgt-solo.rock: $(PUZZLES_OBJDIR)/touch/no_sheet.o
endif

$(PUZZLES_SMALL_OBJ): PUZZLES_OPTIMIZE = -Os

# we suppress all warnings with -w
PUZZLESFLAGS = -I$(PUZZLES_SRCDIR)/dummy $(filter-out			\
		-O%,$(PLUGINFLAGS)) $(PUZZLES_OPTIMIZE)			\
		-Wno-unused-parameter -Wno-sign-compare			\
		-Wno-strict-aliasing -DFOR_REAL				\
		-I$(PUZZLES_SRCDIR)/src -I$(PUZZLES_SRCDIR) -include	\
		$(PUZZLES_SRCDIR)/rbcompat.h -ffunction-sections	\
		-fdata-sections -w

$(PUZZLES_OBJDIR)/sgt-%.rock: $(PUZZLES_OBJDIR)/src/%.o $(PUZZLES_OBJDIR)/help/%.o $(PUZZLES_TEXTS_OBJ) $(PUZZLES_SHARED_OBJ) $(TLSFLIB)
	$(call PRINTS,LD $(@F))$(CC) $(PLUGINFLAGS) -o $(PUZZLES_OBJDIR)/$*.elf \
		$(filter %.o, $^) \
		$(filter %.a, $+) \
		-lgcc $(filter-out -Wl%.map, $(PLUGINLDFLAGS)) -Wl,$(LDMAP_OPT),$(PUZZLES_OBJDIR)/src/$*.map
	$(SILENT)$(call objcopy_plugin,$(PUZZLES_OBJDIR)/$*.elf,$@)

$(PUZZLES_OBJDIR)/sgt-%.rock: $(PUZZLES_OBJDIR)/src/unfinished/%.o $(PUZZLES_OBJDIR)/help/%.o $(PUZZLES_TEXTS_OBJ) $(PUZZLES_SHARED_OBJ) $(TLSFLIB)
	$(call PRINTS,LD $(@F))$(CC) $(PLUGINFLAGS) -o $(PUZZLES_OBJDIR)/$*.elf \
		$(filter %.o, $^) \
		$(filter %.a, $+) \
		-lgcc $(filter-out -Wl%.map, $(PLUGINLDFLAGS)) -Wl,$(LDMAP_OPT),$(PUZZLES_OBJDIR)/src/$*.map
	$(SILENT)$(call objcopy_plugin,$(PUZZLES_OBJDIR)/$*.elf,$@)

$(patsubst $(PUZZLES_OBJDIR)/sgt-%.rock, $(PUZZLES_OBJDIR)/texts/%.o, $(PUZZLES_ROCKS)): \
$(PUZZLES_OBJDIR)/texts/%.o: $(PUZZLES_SRCDIR)/touch/game_texts.c \
		$(PUZZLES_SRCDIR)/puzzles.make $(BUILDDIR)/plugintexts/puzzles_english.h
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<) for $*)$(CC) $(PUZZLESFLAGS) -DTEXTS_FOR_$* -c $< -o $@

# With keys it is rbcompat.h that makes it include the texts, and make dep, which
# runs without that file, doesn't see it
ifneq ($(filter %/touch/drawing.c, $(PUZZLES_SHARED_SRC)),)
$(PUZZLES_OBJDIR)/rockbox.o: $(BUILDDIR)/plugintexts/puzzles.h
endif

# with small edges Loopy would also offer smaller puzzles only
$(PUZZLES_OBJDIR)/src/loopy.o: PUZZLESFLAGS += -DPUZZLES_LARGE_PRESETS

$(PUZZLES_SRCDIR)/rbcompat.h:	$(APPSDIR)/plugin.h			\
				$(APPSDIR)/plugins/lib/pluginlib_exit.h	\
				$(BUILDDIR)/sysfont.h			\
				$(PUZZLES_SRCDIR)/rbassert.h		\
				$(TLSFLIB_DIR)/src/tlsf.h \
				$(BUILDDIR)/lang_enum.h

# special pattern rule for compiling puzzles with extra flags
$(PUZZLES_OBJDIR)/%.o: $(PUZZLES_SRCDIR)/%.c $(PUZZLES_SRCDIR)/puzzles.make $(PUZZLES_SRCDIR)/rbcompat.h
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PUZZLESFLAGS) -c $< -o $@
