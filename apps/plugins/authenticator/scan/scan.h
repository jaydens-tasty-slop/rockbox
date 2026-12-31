/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The scanner, otp.ovl: it looks for a QR code with the camera and returns
 * its text. This is what the app gives it as its parameter. */
#ifndef SCAN_H
#define SCAN_H

#include "../quirc/quirc.h"

/* As in SOURCES */
#if defined(HAVE_CAMERA) || (defined(SIMULATOR) && defined(D30_SL6806))
#define HAVE_SCANNER
#endif

enum scan_result {
    SCAN_GIVEN_UP,                      /* by the user */
    SCAN_FOUND,
    SCAN_NOT_FOUND,                     /* for minutes */
    SCAN_NO_CAMERA,
    SCAN_FAILED,
    SCAN_NO_MEMORY,
};

enum scan_text { SCAN_TITLE, SCAN_HINT, SCAN_OTHER_CODE, SCAN_CLOSER,
                 SCAN_STILL, SCAN_TEXTS };

struct scan_request {
    /* In the player's language, and what is spoken, in English */
    const char *texts[SCAN_TEXTS], *spoken[SCAN_TEXTS];
    bool is_mirrored;                   /* ui_mirror.h */
    const void *memory_end;             /* the app's memory ends there */
    enum scan_result result;
    char text[QUIRC_MAX_PAYLOAD];       /* if FOUND */
};

#endif
