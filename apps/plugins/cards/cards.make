#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

CARDSSRCDIR := $(APPSDIR)/plugins/cards
CARDSBUILDDIR := $(BUILDDIR)/apps/plugins/cards

ROCKS += $(CARDSBUILDDIR)/solitaire.rock $(CARDSBUILDDIR)/blackjack.rock

CARDS_SRC := $(call preprocess, $(CARDSSRCDIR)/SOURCES)
CARDS_OBJ := $(call c2obj, $(CARDS_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(CARDS_SRC)

# each game is its own files and the shared ones
SOLITAIRE_OBJ := $(filter-out $(CARDSBUILDDIR)/blackjack%, $(CARDS_OBJ))
BLACKJACK_OBJ := $(filter-out $(CARDSBUILDDIR)/solitaire%, $(CARDS_OBJ))

$(CARDSBUILDDIR)/solitaire.rock: $(SOLITAIRE_OBJ)
$(CARDSBUILDDIR)/blackjack.rock: $(BLACKJACK_OBJ)

$(CARDSBUILDDIR)/%.o: $(CARDSSRCDIR)/%.c $(CARDSSRCDIR)/cards.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
