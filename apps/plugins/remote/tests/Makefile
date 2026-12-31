# Native tests: make OUT=folder
ROOT := ../../../..
OUT ?= /tmp/remote-tests
CFLAGS := -std=gnu11 -Wall -Wextra -g -fsanitize=address,undefined \
	-Ifake -I$(ROOT)/firmware/export -I$(ROOT)/firmware/usbstack

all: $(OUT)/usb_remote_test $(OUT)/reports_test
	$(OUT)/usb_remote_test
	$(OUT)/reports_test
$(OUT)/usb_remote_test: usb_remote_test.c $(ROOT)/firmware/usbstack/usb_remote.c $(wildcard fake/*.h) $(ROOT)/firmware/export/usb_remote.h
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(filter %.c,$^)
$(OUT)/reports_test: reports_test.c ../reports.c ../reports.h ../sender.h
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DREMOTE_NATIVE_TEST -I.. -o $@ $(filter %.c,$^)
.PHONY: all
