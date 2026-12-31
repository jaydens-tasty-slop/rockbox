/* SPDX-License-Identifier: GPL-2.0-or-later */
/* GNU Chess, chessbox's engine, built again for this plugin: its file stays
 * as it is, and its names and macros stay in this file */
#include "plugin.h"
#ifdef SL6801_FAMILY
/* The 27 KB opening book from the card, into the audio buffer with the
 * engine's tables: the plugin buffer is too small for it (bluetooth.make
 * writes the file, CARDFILES puts it on the card) */
#define GNUCHESS_BOOK_FILE  PLUGIN_DIR "/bluetooth/chess.book"
#endif
#include "../../chessbox/gnuchess.c"
