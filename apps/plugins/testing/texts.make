# SPDX-License-Identifier: GPL-2.0-or-later
# For tests of code that has ids of texts in it: include this after tests.make,
# and let the program depend on $(TEXTS). That is ui_tr(), which gives them in
# English, and what of the library makes texts. A test that needs only the ids
# depends on $(OUT)/plugintexts/NAME.h, NAME being the plugin's.
ROOT := $(abspath ../../../..)
PLUGIN_NAME := $(notdir $(abspath ..))
CFLAGS += -I$(ROOT)/apps/plugins -I$(OUT)

TEXTS := $(OUT)/plugintexts/ui.h $(OUT)/lang.h \
	$(ROOT)/apps/plugins/testing/texts.c \
	$(addprefix $(ROOT)/apps/plugins/lib/ui/ui_,format.c format_values.c \
	number_signs.c)
ifneq ($(wildcard ../lang/english.lang),)
CFLAGS += -DAPP_TEXTS=$(PLUGIN_NAME)_texts \
	-DAPP_TEXTS_H='"plugintexts/$(PLUGIN_NAME)_english.h"'
TEXTS += $(OUT)/plugintexts/$(PLUGIN_NAME).h
endif

$(OUT)/plugintexts/%.h: ../lang/english.lang $(OUT)/plugintexts/ui.h $(OUT)/lang.h \
		$(ROOT)/tools/plugin_texts.pl
	@perl $(ROOT)/tools/plugin_texts.pl header test $(abspath ../lang) $(@D)
	@perl $(ROOT)/tools/plugin_texts.pl rockbox test $(abspath ../lang) $(@D)

$(OUT)/plugintexts/ui.h: $(ROOT)/apps/plugins/lib/ui/lang/english.lang \
		$(ROOT)/tools/plugin_texts.pl
	@mkdir -p $(@D)
	@perl $(ROOT)/tools/plugin_texts.pl header test $(<D) $(@D)
	@perl $(ROOT)/tools/plugin_texts.pl rockbox test $(<D) $(@D)

# Rockbox's own ids, and their texts, come from english.lang as it is
$(OUT)/lang.h: $(ROOT)/apps/lang/english.lang
	@mkdir -p $(@D)
	@sed -n 's/^  id: \(.*\)/\1,/p' $< | sed '1i #pragma once\nenum {' > $@
	@echo '};' >> $@
	@sed -n -e 's/^  id: \(.*\)/[\1] =/p' \
		-e '/<dest>/,/<\/dest>/{s/^    \*: \("[^"]*"\)/\1/p;s/^    \*: none/""/p}' \
		-e 's/^<\/phrase>/"",/p' $< > $(@D)/lang_english.h
