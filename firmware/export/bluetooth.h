/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef BLUETOOTH_H
#define BLUETOOTH_H
/* Bluetooth host stack (firmware/bluetooth/), only with HAVE_BLUETOOTH:
 * A2DP source plus AVRCP buttons and volume, one audio device at a time;
 * a hands-free link only for the headset's battery level. Or, instead of
 * the audio device, a game controller or keyboard (HID) as buttons. The stack
 * runs in its own thread, which exists only while Bluetooth is powered;
 * most calls below just start an action and return. Call them from
 * threads, not interrupts (bt_status() excepted). */
#include <stdbool.h>
#include <stdint.h>
#include "gcc_extensions.h"

#define BT_NAME_MAX 32          /* device name buffer incl. NUL (UTF-8) */
#define BT_ADDR_STR 18          /* bt_addr_format() buffer incl. NUL */

/* Device address, least significant byte first as in HCI. */
typedef struct { uint8_t b[6]; } bt_addr_t;

struct bt_device {
    bt_addr_t addr;
    uint32_t cod;               /* class of device, 0 if unknown */
    char name[BT_NAME_MAX];     /* "" until known */
#ifdef HAVE_BT_TRANSFER
    bool sender;                /* bt_paired_devices(): paired to send or
                                 * take files and never played audio */
#endif
};

/* Class of device: major class peripheral (keyboards, game controllers),
 * and of those a keyboard (or a combined keyboard and mouse) */
#define BT_COD_INPUT(cod)       ((((cod) >> 8) & 0x1f) == 0x05)
#define BT_COD_KEYBOARD(cod)    (BT_COD_INPUT(cod) && ((cod) & 0x40))

/* Coarse state for the status bar and skins (%Bt). Cheap, lock-free,
 * callable from any thread. */
enum bt_status {
    BT_STATUS_OFF,          /* powered down */
    BT_STATUS_ON,           /* powered, no device connected */
    BT_STATUS_CONNECTED,    /* an audio or input device is connected */
    BT_STATUS_STREAMING,    /* ...and the A2DP stream is started */
};
enum bt_status bt_status(void);

/* bt_power(true) allocates the stack (about 10 KB of buflib), starts its
 * thread and waits until the controller is up; false if memory, the
 * thread or the controller is not available. bt_power(false) disconnects,
 * powers the controller down and frees everything (blocks up to ~2 s). */
bool bt_power(bool on);

/* Inquiry for about 10 s; the names of the devices found are fetched
 * afterwards. bt_scanning() stays true until the names are in. */
bool bt_scan(bool start);
bool bt_scanning(void);
/* Copies up to max devices found by the last scan; returns the count. */
int bt_scan_results(struct bt_device *devs, int max);

/* Connect to an audio sink or input device: page, pair if needed (Secure
 * Simple Pairing "Just Works", or PIN 0000; a keyboard with a code typed
 * on it), then open A2DP and AVRCP, or HID. Replaces any current
 * connection. Headsets and input devices may also connect by themselves. */
bool bt_connect(const bt_addr_t *addr);
void bt_disconnect(void);
/* The connected (or connecting) device; false if none. */
bool bt_connected_device(struct bt_device *dev);

/* While a keyboard pairs: the code to type on it, then Enter (buf:
 * BT_CODE_MAX bytes); false at other times. */
#define BT_CODE_MAX 8
bool bt_pairing_code(char *buf);

#ifdef HAVE_BLUETOOTH_HID
/* The buttons that the connected game controller or keyboard holds
 * (BUTTON_PAD_*, firmware/bluetooth/hid.c); the button driver adds them to
 * the target's own. Any context. */
int bt_hid_buttons(void);
#ifdef HAVE_GAMEPAD_GAMES
/* One is connected and its buttons arrive */
bool bt_hid_connected(void);
#endif
#endif

/* The stack posts SYS_BT_AUDIO_CONNECTED when a headset's stream is ready
 * and SYS_BT_AUDIO_DISCONNECTED when it is gone. A screen that drops system
 * events would lose one, so it comes again every 2 s until the apps,
 * having routed the audio for it, call bt_audio_acknowledge(event). */
void bt_audio_acknowledge(long event);

/* Paired devices, most recently used first; their link keys are kept in
 * ROCKBOX_DIR "/bluetooth.dat". */
int bt_paired_devices(struct bt_device *devs, int max);
bool bt_forget(const bt_addr_t *addr);

/* AVRCP absolute volume: a headset that has it plays at the Rockbox volume
 * itself. firmware/sound.c hands every volume change to bt_volume() (cb in
 * centibels within [min_cb, max_cb], in steps of step_cb), which returns
 * true while the headset
 * is the output and takes the volume: the PCM then goes at full scale. The
 * headset's own changes come back as SYS_BT_VOLUME (data: centibels), as
 * does the volume whenever this true/false answer changes. Any thread. */
bool bt_volume(int cb, int min_cb, int max_cb, int step_cb);

/* The connected headset's battery level in percent, -1 until it reports
 * one (over hands-free; headsets without it never do). Any thread. */
int bt_battery(void);

/* As "12:34:56:78:9A:BC" (buf: BT_ADDR_STR bytes); parse returns false
 * on junk. */
void bt_addr_format(const bt_addr_t *addr, char *buf);
bool bt_addr_parse(const char *s, bt_addr_t *addr);

#ifdef HAVE_PLAYBACK_DIAG
/* How the audio link fares (the diagnostic log). The counts run since
 * power-on; behind_ms and low_kbps are the worst since the last call. */
struct bt_media_health {
    uint32_t packets;           /* media packets sent */
    uint32_t waits;             /* ticks that waited for ACL buffers: the
                                 * controller resends what the headset missed */
    uint16_t restarts;          /* fell too far behind: the headset ran dry */
    uint16_t steps_down;        /* bitrate lowered, the link too slow */
    uint16_t behind_ms;
    uint16_t kbps, low_kbps;    /* SBC bitrate now, and the lowest */
    uint8_t max_bitpool;
    const char *mode;           /* channel mode */
};
/* false while no stream is configured. Any thread. */
bool bt_media_health(struct bt_media_health *h);
#endif

/* The debug screen: what the stack knows of the controller, the link, the
 * stream and the profiles, one printf-style call of line() per line
 * (apps/debug_menu.c passes simplelist_addline). Any thread. */
typedef void (*bt_dbg_line_fn)(const char *fmt, ...) ATTRIBUTE_PRINTF(1, 2);
void bt_dbg_info(bt_dbg_line_fn line);

#ifdef HAVE_BT_FILES
/* Discoverable for the given seconds while nothing is connected: a device
 * that searches finds the player and may connect to send a file. 0 ends it. */
#define BT_DISCOVERABLE_TIME 120    /* s: what the menu offers */
bool bt_discoverable(int seconds);

/* Files sent to the player (OBEX object push), one at a time. An offer
 * posts SYS_BT_FILE_OFFER, again every 2 s until the apps answer it with
 * bt_file_accept(), which names the file to write (whose directory must
 * exist and name must not), or bt_file_reject(); an offer left unanswered
 * for BT_FILE_ANSWER_TIME is refused as busy. Once accepted the stack
 * writes the file as it arrives, fastest with the memory of a stopped
 * playback (audio_hard_stop() before accepting): it takes up to ~80 KB
 * until the file ends. bt_file_cancel() stops it, and a file
 * that does not arrive whole is deleted. bt_file_info() describes offer id
 * (0: the latest): answered, it is no longer BT_FILE_OFFERED; it is still
 * known after it ends, while the next is offered and arrives, without its
 * name once a new one is offered or the sender is gone; false for any
 * other. Any thread. */
#define BT_FILE_NAME_MAX 128    /* file name buffer incl. NUL (UTF-8) */
#define BT_FILE_ANSWER_TIME 45  /* s */
enum bt_file_state {
    BT_FILE_OFFERED,        /* waiting for an answer */
    BT_FILE_RECEIVING,      /* accepted, being written */
    BT_FILE_DONE,           /* all of it written and closed */
    BT_FILE_FAILED,         /* refused, cancelled, broken off or not
                             * written: no file left */
};
struct bt_file {
    unsigned int id;        /* which offer: each has its own */
    enum bt_file_state state;
    uint32_t size;          /* bytes, as announced; 0: not announced */
    uint32_t done;          /* bytes written */
    char name[BT_FILE_NAME_MAX];    /* as sent, made a safe file name */
    char device[BT_NAME_MAX];       /* the sender's name, else address */
    bool paired;            /* the sender proved it is a device the user
                             * connected to or took a file from before */
    bool checked;           /* it came with checksums: no damage unseen */
};
bool bt_file_info(unsigned int id, struct bt_file *file);
bool bt_file_accept(unsigned int id, const char *path);
void bt_file_reject(unsigned int id);
void bt_file_cancel(unsigned int id);
#endif

#ifdef HAVE_BT_SEND
/* Files sent to a computer or phone (OBEX object push). bt_push_start()
 * closes the link to a headset, then connects to the device, pairing it if
 * need be; once the connection is ready, bt_push_file() sends a file (its
 * absolute PATH stays the caller's until the file's result is in), then
 * the next once it is ready again. bt_push_cancel() stops the file being
 * sent (before the receiver took it, or while connecting: the connection
 * too). bt_push_end() disconnects. However it ends, the headset is then
 * called again. The apps stop playback first: the sending takes up to
 * ~66 KB of that memory, until the state is BT_PUSH_CLOSED. false:
 * Bluetooth is off, or its one link is taken by another transfer or a
 * plugin. Any thread. */
enum bt_push_state {
    BT_PUSH_CONNECTING,     /* paging, pairing, finding its file service */
    BT_PUSH_READY,          /* connected: the last file's result is in */
    BT_PUSH_OFFERED,        /* a file sent, not yet taken (the receiver's
                             * user may be asked) */
    BT_PUSH_SENDING,        /* taken, being sent */
    BT_PUSH_ENDING,         /* bt_push_end(), no answer yet */
    BT_PUSH_CLOSED,         /* the connection ended: result says why */
};
enum bt_push_result {
    BT_PUSH_OK,
    BT_PUSH_DECLINED,       /* the receiver refused the file */
    BT_PUSH_CANCELLED,
    BT_PUSH_FAILED,         /* not read, or refused on the way */
    BT_PUSH_LOST,           /* the connection was lost */
    BT_PUSH_UNREACHABLE,    /* no connection to the device */
    BT_PUSH_NO_SERVICE,     /* it takes no files */
    BT_PUSH_NO_MEMORY,
};
struct bt_push {
    enum bt_push_state state;
    enum bt_push_result result; /* the last file's, else the connection's */
    unsigned int files;     /* files whose result is in */
    uint32_t size, done;    /* the file's bytes, and those sent */
    bool checked;           /* they go with checksums: no damage unseen */
};
bool bt_push_start(const bt_addr_t *addr);
bool bt_push_file(const char *path);
void bt_push_cancel(void);
void bt_push_end(void);
void bt_push_status(struct bt_push *push);
#endif

#endif /* BLUETOOTH_H */
