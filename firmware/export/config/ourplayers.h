/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * What every player of this port sets: the YP3 family (yp3.h), the SL6806
 * players (sl6806.h) and the Tengsen players (tengsen.h) include this. Here
 * go the switches of shared code that are no player's own: repairs of
 * upstream code and this port's choices in it. A new one goes here, so that
 * no player misses it; a player that must differ #undefs it after the
 * include, with the reason.
 */

/* libc parts whose licence combines with GPLv3 plugins */
#define HAVE_GPL3_COMPATIBLE_LIBC
/* Boot logo: this note under it, in red (apps/main.c) */
#define BOOT_LOGO_NOTE "Unofficial Build"
/* Tables that are only read (the settings list's, the menus') stay in flash,
 * where the program runs, not in RAM (FLASH_CONST, config.h) */
#define CONST_TABLES_IN_FLASH
/* Plugins and codecs must have exactly the core's API struct size, not
 * just no larger: a config change can add or drop #ifdef'd members in the
 * middle and shift every later entry, without an API version bump. Core
 * and modules ship together, so an older module is always stale. Modules
 * also carry a hash of the module API headers (apps/apps.make), which
 * catches layout changes of structs reached by pointer (mp3entry...). */
#define HAVE_EXACT_MODULE_API

#define HAVE_INVISIBLE_CHARS    /* never drawn (font.c, bidi.c) */
#define HAVE_FAT_REPAIRS        /* faults of the common FAT code (fat.c) */
#define HAVE_SETTINGS_REPAIRS   /* config.cfg on a full card (settings.c) */
#define HAVE_PLUGIN_REPAIRS     /* faults of the common plugins */
#define HAVE_RECORDING_REPAIRS  /* faults of the common recording screen */
#define HAVE_TAGTREE_REPAIRS    /* faults of the common database browser */
#define HAVE_QUICK_VORBIS_OPEN  /* its codebooks with less work (libtremor) */
#define HAVE_RTL_REPAIRS        /* faults of the common code in right-to-left
                                 * languages (yesno.c, font.c) */
#define HAVE_MISSING_FILES_SCREEN /* games whose data we can't ship say so */

/* Button events leave room in their queue for system events (button_queue.c) */
#define HAVE_BUTTON_QUEUE_ROOM
/* queue.c: a message taken from behind a waiting sender's leaves no second
 * reference to that sender */
#define QUEUE_CLEARS_MOVED_SENDER
/* file.c: a read or write of exactly one whole sector that is in the file's
 * cache returns its size, not 0 (a 512 byte playlist opened empty) */
#define FILE_CACHED_SECTOR_COUNTS
/* fat.c: a seek takes the disk cache once for each sector of the FAT */
#define HAVE_FAT_CHAIN_RUNS
/* config.cfg changed over USB (the flasher's language, an installer's reset of
 * a theme's keys, a hand edit) loads at once (settings.c); else the old one
 * stays in memory and the next save writes it back */
#define HAVE_USB_SETTINGS_RELOAD

/* A question too long for the theme's list area takes the whole screen, so
 * that the two answers always show (gui/yesno.c) */
#define HAVE_YESNO_FIT
/* Empty lines that group a plugin's menu (ID2P(VOICE_BLANK)) have no icon */
#define HAVE_MENU_SEPARATORS
/* gui/splash.c: a character wider than the box is clipped; the word wrap never
 * got past it, and hung (upstream's too) */
#define HAVE_SPLASH_CLIP_WIDE
/* Damaged pictures are refused where they would crash or hang the JPEG and
 * BMP decoders (apps/recorder) */
#define HAVE_PICTURE_CHECKS
/* gui/splash.c: the audio thread's messages are shown by the UI thread; its
 * own stack is too small to draw a glyph that has to come from the card */
#define HAVE_SPLASH_ON_UI_THREAD
/* The keys let the codec run between their rows (keyboard.c,
 * keyboard_modern.c): drawn in one go they left gaps in Opus and AAC */
#define HAVE_KBD_DRAW_YIELD
/* skin_parser.c: a picture's name stays in the parsed skin while the picture is
 * loaded, not in a copy on the stack: that is the deepest the UI thread gets */
#define HAVE_SKIN_NAMES_IN_PLACE
/* playback.c, settings.c: a song or font that can't be loaded says why, once
 * for a row of songs: no file slot left, Ogg pages over the decoder's memory */
#define HAVE_LOAD_MESSAGES
/* tagcache.c: a database file that isn't opened because too many files are open
 * says nothing about the database, unless it was to be written. It counted as
 * broken, and the next visit asked "Initialize now?", where Yes builds it anew */
#define TAGCACHE_STAYS_READY
/* talk.c: nothing is spoken before the sound output is up. The voice thread
 * waits for that, and the caller for the voice thread: the progress bar of a
 * database update finished at the start hung every start (upstream's too) */
#define TALK_WAITS_FOR_AUDIO
/* recording.c: the message after a recording error waits for its key and lets
 * the other threads run */
#define RECORDING_ERROR_WAITS

/* playback.c: a seek on a track that is not loaded yet ends seek mode;
 * upstream leaves ff_rw_mode set, so PCM stays paused for good (torture
 * shuffle: a hold-seek then a skip, playing at 3801 ms with ff_rw 1) */
#define PLAYBACK_SEEK_UNLOADED_ENDS_FFRW
/* playback.c: at a change of song its details are taken from the buffer once
 * the lock is held. While that was waited for they could move, and the song
 * then had audio data for a title and a length */
#define ID3_TAKEN_UNDER_LOCK
/* playback.c: a song that fails to load closes all it has opened */
#define FAILED_TRACK_CLOSES_ALL
/* buffering.c: no new handle where a running read still writes, though the
 * codec has cut the file's tag off meanwhile */
#define BUFFERING_RESERVES_RUNNING_READ
/* buffering.c: a song is only added where the bytes that align its data fit too.
 * With less room its data began behind the first handle's start, and the file
 * was read over every song in the buffer */
#define BUFFERING_RESERVES_ALIGN_PAD
/* buffering.c: a codec or an atomic audio file that is moved keeps its end. As
 * many bytes of it stayed behind as there are before its data to align it */
#define BUFFERING_MOVES_ALIGN_PAD
/* playback.c: a song waiting for room keeps the codec it has buffered, it was
 * opened again at each try and the one before stayed open */
#define BUFFERED_CODEC_ONCE
/* playback.c: a song whose loading goes on once there is room keeps the
 * cuesheet it has loaded, it was forgotten */
#define CUESHEET_STAYS_ON_RETRY
/* A seek the codec never took is dropped as it exits (codec_thread.c): run
 * again, it could deadlock with the next seek */
#define CODEC_DROP_UNTAKEN_SEEK
/* pcm_mixer.c: a channel that starts as the 3 s of silence after the last
 * one runs out restarts the PCM; upstream's stops under it (a playback
 * stall at 0 ms that never ends, seen in torture runs) */
#define MIXER_IDLE_RESTART

/* An MP3's tags count once against its header's byte count
 * (metadata/mp3.c): with a large cover the header was thrown away */
#define MP3_TAGS_COUNTED_ONCE
/* mpa.c: a start skip of exactly one frame (encoder delay + decoder latency
 * = 576 or 1152) is used up; upstream keeps it and plays nothing */
#define HAVE_MPA_WHOLE_FRAME_SKIP
/* metadata/mp4.c, libm4a: play fragmented MP4 (DASH and HLS downloads),
 * whose frame tables are spread through the file */
#define HAVE_MP4_FRAGMENTS
/* the same: an audiobook opens without its tables being read through */
#define HAVE_MP4_LONG_FILES
/* libm4a: ALAC whose sample entry holds more than the decoder's atom (ffmpeg's
 * MP4 writer adds a bit rate) plays, and a file of one frame does not divide by
 * zero */
#define HAVE_MP4_REPAIRS
/* lib/ogg_skip.c: Opus, Speex and Vorbis step over comments of more than a page
 * (a cover) by the Ogg page headers. Read through, a 100 KB cover kept Opus
 * silent for 15 s */
#define OGG_SKIP_LARGE_COMMENTS
/* opus.c: a seek is taken between two packets. Taken only after the rest of
 * what was read, 16 KB, a jump in speech at 20 kbps waited for up to 6 s of
 * it to be decoded, and the PCM buffer ran dry meanwhile */
#define OPUS_SEEK_IN_PAGE
/* speex.c: a seek starts the Ogg stream afresh; a seek just after the last
 * packet left it at its end, and the pages piled up undecoded */
#define SPEEX_SEEK_RESETS_STREAM
/* speex.c: seek by bisection; upstream's failed whenever its first guess
 * overshot, and elapsed then ran past the length (torture shuffle stuck) */
#define SPEEX_SEEK_BISECT
/* libspeex/oggframing.c: a stream buffer that can't grow drops the page, where
 * upstream's wrote through NULL */
#define SPEEX_OGG_ALLOC_CHECKED
/* vorbis.c: a read called off for the next seek is an error to Tremor, not the
 * file's end. It stepped back to the song's start 1 KB at a time, with a new
 * fill of the buffer for each: up to 16 s of silence after quick seeks */
#define VORBIS_READ_ABORTS_SEEK
/* wavpack.c: the file ends where its APE tag starts, as for MP3. With a cover
 * in it the decoder looked for a block through 1 MB of it at the song's end
 * (4 s), and seeks were off by its share of the file */
#define WAVPACK_STRIP_TAG
/* alac.c: no data left ends the track; upstream's decoded the NULL it got
 * (a seek raced to the stream's end) */
#define ALAC_STREAM_END_CHECKED
/* wmadeci.c: a song's first frame isn't mixed with the last of the one before
 * (as with WMA_HEAP_BUFFERS) */
#define WMA_CLEAR_FRAME_OUT
