/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A test of the talk between two players, in place of voices: build with
 * -DTALKIE_TEST=1. Both talk all the time. Every two seconds the one who
 * called sends a tone; the other one, when it plays it, sends one back at
 * once. Half of that round trip is how long a voice is on its way, from the
 * microphone's block to the speaker's. After a minute it measures the CPU's
 * load. All of it goes to the log, "talk test: ...", every ten seconds and at
 * the end. */
#ifndef TALKIE_TEST_SIGNAL_H
#define TALKIE_TEST_SIGNAL_H

#ifndef TALKIE_TEST
#define TALKIE_TEST 0
#endif

#include "plugin.h"

#if TALKIE_TEST
void test_measure_idle(void);       /* before there is a link; takes 3 s */
void test_begin(void);
void test_tick(void);
int16_t test_sample(void);          /* from interrupts, as is the next */
void test_heard(int sample);
#else
static inline void test_measure_idle(void) { }
static inline void test_begin(void) { }
static inline void test_tick(void) { }
static inline int16_t test_sample(void) { return 0; }
static inline void test_heard(int sample) { (void)sample; }
#endif

#endif
