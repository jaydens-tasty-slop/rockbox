# SPDX-License-Identifier: GPL-2.0-or-later
# What the Makefiles in apps/plugins/*/tests share. They test on a PC what a
# plugin works out, and are not part of Rockbox's build:
#
#     make -C apps/plugins/NAME/tests test             quick
#     make -C apps/plugins/NAME/tests fuzz SECONDS=300   long, for some
#
# Nothing is written outside OUT. A Makefile sets TESTS, programs that need no
# arguments and exit with 0 when all is well, and FUZZERS, programs that take
# the number of seconds to try random things for. Then it includes this and says
# what each is made of:
#
#     $(OUT)/x_test: x_test.c ../x.c $(HEADERS)
#
# Each runs in an empty folder of its own, so they can run at the same time.
OUT ?= /tmp/rockbox-plugin-tests/$(notdir $(abspath ..))
override OUT := $(abspath $(OUT))
SECONDS ?= 60
HEADERS := $(wildcard *.h ../*.h)
SANITIZE := -fsanitize=address,undefined -fno-sanitize-recover=all
# -idirafter: apps/plugins is looked in last, for the headers of lib/ui that
# need no screen (lib/ui/ui_numbers.h) and that a test has no own one for
CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra $(SANITIZE) -idirafter ../..

# A test that fails with abort() leaves no core dump and starts no crash
# reporter: a limit of 1 byte, which all that make starts inherits, tells Linux
# so. ASan would set it to 0, which a reporter doesn't heed.
NO_CORES := $(shell prlimit --core=1:1 --pid $$PPID 2>/dev/null)
# A sanitizer's report ends the test with 99: its usual 1 can be what a step
# in a child process returns when all is well (lib/tests).
export ASAN_OPTIONS := disable_coredump=0:exitcode=99:$(ASAN_OPTIONS)
export UBSAN_OPTIONS := exitcode=99:$(UBSAN_OPTIONS)

.PHONY: test fuzz check-formats
test: check-formats $(TESTS:%=run-%)

# snprintf() has no long long on players with little memory
check-formats:
	@! grep -nE '%[-+ #0-9.*]*ll[diuxX]' $(wildcard ../*.c) /dev/null

run-%: $(OUT)/%
	$(in_empty_folder) $<

fuzz: $(FUZZERS:%=fuzz-%)

fuzz-%: $(OUT)/%
	$(in_empty_folder) $< $(SECONDS)

# Before a command: "$(in_empty_folder) command arguments"
in_empty_folder = @mkdir -p $(OUT)/$@.files && cd $(OUT)/$@.files && \
	find . -mindepth 1 -delete &&

# A program of the sources and objects it depends on. One that a test includes
# is named twice, so that a change of it counts too:
#
#     $(OUT)/x_test: INCLUDED := ../x.c
#     $(OUT)/x_test: x_test.c ../x.c $(HEADERS)
define build_program
@mkdir -p $(OUT)
$(CC) $(CFLAGS) $(filter-out $(INCLUDED),$(filter %.c %.o,$^)) -o $@ -lm
endef
$(sort $(TESTS:%=$(OUT)/%) $(FUZZERS:%=$(OUT)/%)):
	$(build_program)

# The same for clang's libFuzzer, and a run of it on the inputs found so far
define build_libfuzzer
@mkdir -p $(OUT)
clang $(CFLAGS) -fsanitize=fuzzer $(filter %.c %.o,$^) -o $@ -lm
endef
run_libfuzzer = @mkdir -p $(OUT)/corpus && cd $(OUT) && \
	$< -max_total_time=$(SECONDS) $(1) corpus
