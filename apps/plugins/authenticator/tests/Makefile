# SPDX-License-Identifier: GPL-2.0-or-later
# What Authenticator knows, and its codes against Python's:
# ../../testing/tests.make says how to run this
TESTS := otp_test qr_decode_test
include ../../testing/tests.make

CFLAGS += -I. -I../..
# base32_decode() shifts an int until its top bits are gone
OLD_FLAGS := -std=gnu99 -w -g -O1 -fsanitize=address -fwrapv -fms-extensions \
	-I. -I../.. -I$(OUT)
MODEL := accounts import moment otpauth view_state zones
LIBRARY := $(addprefix ../../lib/ui/,ui_files.c ui_saved.c ui_utf8.c) \
	../../lib/set_clock.c ../../lib/ui/ui_files.h
OLD_CODE := $(OUT)/otp_code.o $(OUT)/sha1.o $(OUT)/old_otp.o

test: run-codes run-pictures
run-codes: $(OUT)/otp_test
	$(in_empty_folder) python3 $(abspath check.py) $<

# Takes seconds; "make table" and "make damaged SECONDS=300" take minutes
PICTURES := $(OUT)/qr_test $(abspath qr_codes.txt)
run-pictures: $(OUT)/qr_test
	$(in_empty_folder) $(PICTURES)
table: $(OUT)/qr_test
	$(in_empty_folder) $(PICTURES) table
damaged: $(OUT)/qr_test
	$(in_empty_folder) $(PICTURES) damaged $(SECONDS)
.PHONY: table damaged

QR := ../quirc/decode.c ../quirc/version_db.c
$(OUT)/qr_test: CFLAGS += -O2
$(OUT)/qr_test: qr_test.c qr_draw.c ../qr_read.c ../qr_grid.c \
		../quirc/identify.c $(QR) ../quirc/quirc.h $(HEADERS)
	$(build_program)
$(OUT)/qr_decode_test: INCLUDED := ../quirc/decode.c
$(OUT)/qr_decode_test: qr_decode_test.c $(QR) ../quirc/quirc.h

$(OUT)/otp_test: otp_test.c support.c $(MODEL:%=../%.c) $(OLD_CODE) \
		$(LIBRARY) $(HEADERS)

$(OUT)/old_source.c: ../../otp.c
	@mkdir -p $(OUT)
	grep -v '^#include' $< > $@
$(OUT)/otp_code.o: ../otp_code.c $(HEADERS)
$(OUT)/sha1.o: ../../lib/sha1.c
$(OUT)/old_otp.o: old_otp.c $(OUT)/old_source.c $(HEADERS)
$(OLD_CODE):
	@mkdir -p $(OUT)
	$(CC) $(OLD_FLAGS) -c $< -o $@
