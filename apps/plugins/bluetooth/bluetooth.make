#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# Plugins that talk to another player (player_link.h). Each is a folder with a
# SOURCES of its own, and is linked with the multiplayer layer.

BTSRCDIR := $(APPSDIR)/plugins/bluetooth
BTBUILDDIR := $(BUILDDIR)/apps/plugins/bluetooth

# folder:plugin
BTPLUGINS := $(notdir $(call preprocess, $(BTSRCDIR)/PLUGINS))

BTCOMMON_SRC := $(call preprocess, $(BTSRCDIR)/SOURCES)
BTCOMMON_OBJ := $(call c2obj, $(BTCOMMON_SRC))
OTHER_SRC += $(BTCOMMON_SRC)

define btplugin
BT_$(2)_SRC := $$(call preprocess, $$(BTSRCDIR)/$(1)/SOURCES)
OTHER_SRC += $$(BT_$(2)_SRC)
ROCKS += $$(BTBUILDDIR)/$(2).rock
$$(BTBUILDDIR)/$(2).rock: $$(call c2obj, $$(BT_$(2)_SRC)) $$(BTCOMMON_OBJ)
endef
$(foreach p,$(BTPLUGINS),$(eval $(call btplugin,$(word 1,$(subst :, ,$(p))),$(word 2,$(subst :, ,$(p))))))

# the clicker has the pages of the USB remote control (../remote/remote.make)
$(BTBUILDDIR)/clicker.rock: $(REMOTE_PAGES_OBJ)

# chess's opening book as a card file (chessbox's table, as shorts), which the
# engine reads on the players whose plugin buffer is too small for it
# (chess/engine.c); the others link the table and leave the file be
$(BTBUILDDIR)/chessbox.rock: $(BTBUILDDIR)/chess/chess.book
$(BTBUILDDIR)/chess/chess.book: $(APPSDIR)/plugins/chessbox/opening.c
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,BOOK $(subst $(ROOTDIR)/,,$<))perl -ne \
		'print pack("v*", map(hex, /0x([0-9A-Fa-f]{4})/g)) if /^\s*0x/' $< > $@

$(BTBUILDDIR)/%.o: $(BTSRCDIR)/%.c $(BTSRCDIR)/bluetooth.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@
