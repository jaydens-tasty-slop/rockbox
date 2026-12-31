# SPDX-License-Identifier: GPL-2.0-or-later
# The library's texts: ../../../testing/tests.make says how to run this
TESTS := texts_test format_test order_test utf8_test
FUZZERS := texts_fuzz
include ../../../testing/tests.make

ROOT := $(abspath ../../../../..)
PLUGIN_TEXTS := perl $(ROOT)/tools/plugin_texts.pl
SAMPLE := $(abspath sample/lang)
CFLAGS += -I. -I.. -I$(OUT) -I$(ROOT)/apps/plugins -I$(ROOT)/firmware/include \
	-I$(ROOT)/firmware/export \
	-DSAMPLE_FILE='"$(OUT)/deutsch.apps"'
READER := sample.c ../ui_texts_file.c ../ui_texts_part.c \
	$(ROOT)/firmware/common/crc32.c

test: run-tool

$(OUT)/texts_test: texts_test.c $(READER) $(HEADERS) $(OUT)/deutsch.apps
$(OUT)/texts_fuzz: texts_fuzz.c $(READER) $(HEADERS) $(OUT)/deutsch.apps
$(OUT)/format_test: format_test.c ../ui_format_values.c ../ui_linebreak.c \
	../ui_utf8.c ../ui_number_signs.c ../ui_plural.c $(HEADERS) $(OUT)/deutsch.apps

$(OUT)/order_test: order_test.c ../ui_order.c $(HEADERS)
$(OUT)/utf8_test: utf8_test.c ../ui_utf8.c ../ui_utf8.h

$(OUT)/deutsch.apps: $(wildcard sample/lang/*.lang) $(ROOT)/tools/plugin_texts.pl
	@mkdir -p $(OUT)/plugintexts
	@$(PLUGIN_TEXTS) header test $(abspath ../lang) $(OUT)/plugintexts
	@$(PLUGIN_TEXTS) header test $(SAMPLE) $(OUT)/plugintexts
	@$(PLUGIN_TEXTS) rockbox test $(SAMPLE) $(OUT)/plugintexts
	@$(PLUGIN_TEXTS) pack test deutsch $@ $(SAMPLE)

.PHONY: run-tool
run-tool:
	perl plugin_texts_test.pl $(ROOT)/tools/plugin_texts.pl $(SAMPLE) $(OUT)
