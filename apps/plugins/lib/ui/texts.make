#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# The texts of the plugins on the plugin UI library: of each with a folder
# lang, or for APP.c a folder lang/APP, and of the library. English becomes a header, plugintexts/APP.h, and
# every other language one file for the card with the texts of all of them,
# apps/lang/deutsch.apps. buildzip.pl copies those beside deutsch.lng.

PLUGIN_TEXTS_PL := $(TOOLSDIR)/plugin_texts.pl
PLUGIN_TEXTS_DIR := $(BUILDDIR)/plugintexts
PLUGIN_TEXTS_TARGET = $(MODELNAME):`cat $(BUILDDIR)/apps/genlang-features`

PLUGIN_LANG_DIRS := $(patsubst %/english.lang,%,\
	$(wildcard $(APPSDIR)/plugins/lib/ui/lang/english.lang \
	$(PLUGINSUBDIRS:%=%/lang/english.lang) \
	$(patsubst $(APPSDIR)/plugins/%.c,$(APPSDIR)/plugins/lang/%/english.lang,\
	$(filter %.c,$(PLUGINS_SRC)))))
PLUGIN_LANG_FILES := $(wildcard $(PLUGIN_LANG_DIRS:%=%/*.lang))
PLUGIN_LANGUAGES := $(filter-out english,\
	$(sort $(basename $(notdir $(PLUGIN_LANG_FILES)))))
PLUGIN_LANG_PACKS := $(PLUGIN_LANGUAGES:%=$(BUILDDIR)/apps/lang/%.apps)

# The source of the app that a folder lang is of
plugin_texts_source = $(if $(filter %/lang,$(1)),$(wildcard \
	$(addprefix $(1:%/lang=%)/,*.[ch] */*.[ch] */*/*.[ch])),\
	$(APPSDIR)/plugins/$(notdir $(1)).c)

# $(1): a folder lang, $(2): its plugin, $(3): the plugin's source
define plugin_texts_header
$(PLUGIN_TEXTS_DIR)/$(2).h: $(1)/english.lang $(BUILDDIR)/apps/genlang-features \
		$(PLUGIN_TEXTS_PL) $(TOOLSDIR)/genlang
	$$(call PRINTS,GEN plugintexts/$(2).h)mkdir -p $$(@D)
	$$(SILENT)perl $(PLUGIN_TEXTS_PL) header $$(PLUGIN_TEXTS_TARGET) $(1) $$(@D)
$(PLUGIN_TEXTS_DIR)/$(2)_english.h: $(PLUGIN_TEXTS_DIR)/$(2).h \
		$(PLUGIN_TEXTS_DIR)/$(2)_rockbox.h ;
# Rockbox's own texts that it takes, in English: only the file with the English
# ones includes it, so a change in the source doesn't build the whole app again
$(PLUGIN_TEXTS_DIR)/$(2)_rockbox.h: $(3) $(APPSDIR)/lang/english.lang \
		$(BUILDDIR)/apps/genlang-features $(PLUGIN_TEXTS_PL) $(TOOLSDIR)/genlang
	$$(call PRINTS,GEN plugintexts/$(2)_rockbox.h)mkdir -p $$(@D)
	$$(SILENT)perl $(PLUGIN_TEXTS_PL) rockbox $$(PLUGIN_TEXTS_TARGET) $(1) $$(@D)
# an app's header includes the library's: what depends on one does on both
$(PLUGIN_TEXTS_DIR)/$(2).h: $(filter-out $(PLUGIN_TEXTS_DIR)/$(2).h,$(PLUGIN_TEXTS_DIR)/ui.h)
endef
$(foreach dir,$(PLUGIN_LANG_DIRS),\
	$(eval $(call plugin_texts_header,$(dir),$(notdir $(patsubst %/lang,%,$(dir))),\
	$(call plugin_texts_source,$(dir)))))

# RockTrack is also on a player without the library, in English
ifndef PLUGIN_TEXTS_ONLY_ENGLISH
# A language's own files, and the English ones: they say what fits
$(PLUGIN_LANG_PACKS): $(BUILDDIR)/apps/lang/%.apps: $(PLUGIN_LANG_FILES) \
		$(BUILDDIR)/apps/genlang-features $(PLUGIN_TEXTS_PL) $(TOOLSDIR)/genlang
	$(call PRINTS,GEN $(subst $(BUILDDIR)/,,$@))mkdir -p $(@D)
	$(SILENT)perl $(PLUGIN_TEXTS_PL) pack $(PLUGIN_TEXTS_TARGET) $* $@ $(PLUGIN_LANG_DIRS)

build: $(PLUGIN_LANG_PACKS)

# Warns of an app without room for a language. Rockbox's `make rocks` doesn't,
# but `make plugin-texts-room` does, for the plugins that are built.
ifndef APP_TYPE
CHECK_TEXTS_ROOM = perl $(PLUGIN_TEXTS_PL) room $(OC:objcopy=nm) \
	$(BUILDDIR)/apps/plugins $(PLUGIN_LANG_PACKS)
PLUGIN_TEXTS_CHECKED := $(BUILDDIR)/apps/lang/room.checked

$(PLUGIN_TEXTS_CHECKED): $(ROCKS) $(PLUGIN_LANG_PACKS)
	$(SILENT)$(CHECK_TEXTS_ROOM)
	$(SILENT)touch $@

.PHONY: plugin-texts-room
plugin-texts-room: $(PLUGIN_LANG_PACKS)
	$(SILENT)$(CHECK_TEXTS_ROOM)

build: $(PLUGIN_TEXTS_CHECKED)
endif
endif
