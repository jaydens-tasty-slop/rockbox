#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

SUDOKUSRCDIR := $(APPSDIR)/plugins/sudoku
SUDOKUBUILDDIR := $(BUILDDIR)/apps/plugins/sudoku

ROCKS += $(SUDOKUBUILDDIR)/sudoku.rock

SUDOKU_SRC := $(call preprocess, $(SUDOKUSRCDIR)/SOURCES)
SUDOKU_OBJ := $(call c2obj, $(SUDOKU_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(SUDOKU_SRC)

# The row of buttons and the small numbers are the puzzles'. They are compiled
# again here: the puzzles have flags of their own.
SUDOKU_SHARED_OBJ :=
ifneq ($(filter %/modern/main.c, $(SUDOKU_SRC)),)
SUDOKU_SHARED_OBJ := $(SUDOKUBUILDDIR)/puzzles/icon_bar.o \
	$(SUDOKUBUILDDIR)/puzzles/lettering.o
endif

$(SUDOKUBUILDDIR)/sudoku.rock: $(SUDOKU_OBJ) $(SUDOKU_SHARED_OBJ)

$(SUDOKUBUILDDIR)/puzzles/%.o: $(APPSDIR)/plugins/puzzles/touch/%.c \
		$(APPSDIR)/plugins/puzzles/touch/%.h $(SUDOKUSRCDIR)/sudoku.make \
		$(BUILDDIR)/sysfont.h $(BUILDDIR)/lang_enum.h
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
