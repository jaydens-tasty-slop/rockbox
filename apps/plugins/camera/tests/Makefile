# SPDX-License-Identifier: GPL-2.0-or-later
# The camera's files: ../../testing/tests.make says how to run this
TESTS := jpeg_test
include ../../testing/tests.make

CFLAGS += -O2 -Ihost -I.. -I../sim -I../..
HEADERS += $(wildcard host/*.h ../sim/*.h)

test: run-avi run-take
run-avi: $(OUT)/avi_test
run-take: $(OUT)/take_test
# They make a hundred thousand files, one after the other: in memory
run-avi run-take:
	@folder=$$(mktemp -d -p "$$([ -w /dev/shm ] && echo /dev/shm || echo $(OUT))") && \
	trap 'rm -r "$$folder"' EXIT && $< "$$folder"

$(OUT)/jpeg_test: jpeg_test.c $(wildcard ../sim/jpeg_*.c) $(HEADERS)
$(OUT)/avi_test: avi_test.c $(wildcard ../avi_*.c) ../block_file.c $(HEADERS)
	$(build_program)
$(OUT)/take_test: take_test.c $(wildcard ../avi_*.c) ../block_file.c ../exif.c \
		../photo.c ../recorder.c $(HEADERS)
	$(build_program)
