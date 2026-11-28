/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox Project
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "thread.h"
#include "button.h"
#include "efi.h"

/* Keyboard input.
 *
 * We want real key press and release (held buttons, chording, a clean
 * tap-vs-hold), which the firmware's console input does not give us. So at
 * startup we take the keyboard away from the firmware's own driver and read
 * the hardware ourselves, choosing the best backend the machine offers:
 *
 *   USB HID  claim_usb_keyboard(): the firmware exposes every USB device via
 *            EFI_USB_IO_PROTOCOL. We find the HID boot-keyboard interface,
 *            DisconnectController() the firmware's USB keyboard driver, put the
 *            device in boot protocol and poll its interrupt endpoint. Each
 *            8-byte boot report is a snapshot of the keys currently held, so
 *            release and hold simply fall out of it. Before trusting a device
 *            we confirm a GET_REPORT round-trips, and if polling later starts
 *            erroring we ConnectController() it straight back to the firmware.
 *
 *   PS/2     claim_ps2_keyboard(): on an i8042 machine (including many laptops,
 *            whose internal keyboard the embedded controller presents as ACPI
 *            PNP0303) we DisconnectController() the firmware's i8042 driver so
 *            it stops draining port 0x60, then read ports 0x60/0x64 directly
 *            (scan code set 1) for make and break codes.
 *
 *   console  Failing both, EFI_SIMPLE_TEXT_INPUT_PROTOCOL. Firmware reports key
 *            presses (plus typematic repeats) but never releases, so a button
 *            is held from its first keystroke until repeats stop arriving:
 *            holding a key reads as a short press, a gap of about half a second
 *            (the typematic delay), then a held button, and Shift + a letter
 *            key gives an explicit long press.
 *
 * A real-input backend (USB HID or PS/2) is taken over only when one is found
 * and verified; the firmware console (con_in) is always polled alongside it, so
 * input is never lost even if a takeover misbehaves or we grabbed the wrong
 * device. A keyboard we take over no longer reaches con_in, so keystrokes are
 * not double-counted.
 *
 * Layout:
 *   arrows              up/down/left/right
 *   enter               select
 *   esc, backspace      back
 *   m, tab              menu
 *   space, p            play
 *   +/=, pgup           volume up
 *   -, pgdn             volume down
 *   [ or ,  home        previous
 *   ] or .  end         next
 *   q, F10              power
 */

#define TAP_TICKS       (HZ / 12)   /* minimum press length */
#define REPEAT_TICKS    (HZ / 6)    /* longest gap between repeats */
#define LONG_TICKS      (HZ)        /* explicit long press */

static int held_button;
static long release_tick;

static long input_stack[DEFAULT_STACK_SIZE / sizeof(long)];
static const char input_thread_name[] = "uefi input";

/* Which backend init selected (see the comment at the top of the file). */
enum input_mode { INPUT_CON, INPUT_PS2, INPUT_USB };
static enum input_mode input_mode;

/* --- PS/2 (i8042) keyboard: real make/break codes, the primary path --- */

#define PS2_DATA        0x60
#define PS2_STATUS      0x64
#define PS2_STR_OBF     0x01        /* output buffer full (data available) */
#define PS2_STR_AUX     0x20        /* byte came from the aux port (mouse) */
#define PS2_STUCK_TICKS (HZ)        /* drop a key if neither a break code nor
                                       a typematic repeat refreshes it */
#define PS2_MIN_PRESS   2           /* keep a make visible this many ticks so
                                       the button tick samples it, even when a
                                       make and its break land in one poll */

static int ps2_buttons;             /* bitmask of currently-held buttons */
static int ps2_release_pending;     /* break seen, waiting out the min hold */
static long ps2_press_min[13];      /* earliest tick a button may be released */
static long ps2_deadline[13];       /* per-button lost-break watchdog */
static bool ps2_extended;           /* previous byte was the 0xe0 prefix */
static uint8_t ps2_last_raw;        /* last scan byte seen, for the debug menu */

static inline uint8_t inb(uint16_t port)
{ uint8_t v; asm volatile("inb %1,%0" : "=a"(v) : "Nd"(port)); return v; }

/* Scan code set 1 -> button. The arrow keys and the grey navigation block
 * are 0xe0-prefixed; the numeric keypad sends the same codes unprefixed and
 * is mapped as a second d-pad. */
static int ps2_map(bool ext, uint8_t code)
{
    if (ext)
    {
        switch (code)
        {
        case 0x48: return BUTTON_UP;
        case 0x50: return BUTTON_DOWN;
        case 0x4b: return BUTTON_LEFT;
        case 0x4d: return BUTTON_RIGHT;
        case 0x1c: return BUTTON_SELECT;    /* keypad enter */
        case 0x49: return BUTTON_VOL_UP;    /* page up */
        case 0x51: return BUTTON_VOL_DOWN;  /* page down */
        case 0x47: return BUTTON_PREV;      /* home */
        case 0x4f: return BUTTON_NEXT;      /* end */
        default:   return 0;
        }
    }
    switch (code)
    {
    case 0x1c: return BUTTON_SELECT;        /* enter */
    case 0x01: return BUTTON_BACK;          /* esc */
    case 0x0e: return BUTTON_BACK;          /* backspace */
    case 0x0f: return BUTTON_MENU;          /* tab */
    case 0x32: return BUTTON_MENU;          /* m */
    case 0x39: return BUTTON_PLAY;          /* space */
    case 0x19: return BUTTON_PLAY;          /* p */
    case 0x0d: return BUTTON_VOL_UP;        /* = + */
    case 0x0c: return BUTTON_VOL_DOWN;      /* - _ */
    case 0x1a: return BUTTON_PREV;          /* [ */
    case 0x33: return BUTTON_PREV;          /* , */
    case 0x1b: return BUTTON_NEXT;          /* ] */
    case 0x34: return BUTTON_NEXT;          /* . */
    case 0x10: return BUTTON_POWER;         /* q */
    case 0x44: return BUTTON_POWER;         /* f10 */
    case 0x48: return BUTTON_UP;            /* keypad 8 */
    case 0x50: return BUTTON_DOWN;          /* keypad 2 */
    case 0x4b: return BUTTON_LEFT;          /* keypad 4 */
    case 0x4d: return BUTTON_RIGHT;         /* keypad 6 */
    default:   return 0;
    }
}

static void poll_ps2(void)
{
    for (int guard = 0; guard < 64; guard++)
    {
        uint8_t status = inb(PS2_STATUS);
        if (status == 0xff)             /* no controller: the bus floats high */
            return;
        if (!(status & PS2_STR_OBF))
            break;

        uint8_t data = inb(PS2_DATA);
        ps2_last_raw = data;
        if (status & PS2_STR_AUX)        /* mouse byte: drain and ignore */
            continue;
        if (data == 0xe0)                /* extended-key prefix */
        {
            ps2_extended = true;
            continue;
        }
        if (data == 0xe1)                /* pause/break: ignore the sequence */
        {
            ps2_extended = false;
            continue;
        }

        bool release = data & 0x80;
        int btn = ps2_map(ps2_extended, data & 0x7f);
        ps2_extended = false;
        if (!btn)
            continue;

        int i = __builtin_ctz(btn);
        int oldlevel = disable_irq_save();
        if (release)
            /* Defer the release so a make+break landing in the same poll
             * still registers: it clears once the min hold has elapsed. */
            ps2_release_pending |= btn;
        else
        {
            ps2_buttons |= btn;
            ps2_release_pending &= ~btn;    /* re-pressed, or typematic repeat */
            ps2_press_min[i] = current_tick + PS2_MIN_PRESS;
            ps2_deadline[i] = current_tick + PS2_STUCK_TICKS;
        }
        restore_irq(oldlevel);
    }

    /* Retire held buttons: a pending release takes effect once the key has
     * been visible for the minimum hold; the watchdog drops a key whose break
     * code was lost once its typematic repeats stop refreshing it. */
    int oldlevel = disable_irq_save();
    for (int i = 0; i < 13; i++)
    {
        int bit = 1 << i;
        if (!(ps2_buttons & bit))
            continue;
        bool min_held = TIME_AFTER(current_tick, ps2_press_min[i]);
        if (((ps2_release_pending & bit) && min_held) ||
            TIME_AFTER(current_tick, ps2_deadline[i]))
        {
            ps2_buttons &= ~bit;
            ps2_release_pending &= ~bit;
        }
    }
    restore_irq(oldlevel);
}

/* Walk a device path looking for the ACPI PNP0303 (PS/2 keyboard) node. */
static bool is_ps2_keyboard(efi_device_path_t *dp)
{
    while (dp->type != EFI_DP_TYPE_END)
    {
        unsigned len = dp->length[0] | (dp->length[1] << 8);
        if (len < sizeof(efi_device_path_t))
            break;                      /* malformed node: give up */
        if (dp->type == EFI_DP_TYPE_ACPI &&
            dp->subtype == EFI_DP_SUBTYPE_ACPI &&
            len >= sizeof(efi_acpi_device_path_t) &&
            ((efi_acpi_device_path_t *)dp)->hid == EFI_PNP_KEYBOARD)
            return true;
        dp = (efi_device_path_t *)((uint8_t *)dp + len);
    }
    return false;
}

/* Take the PS/2 keyboard away from the firmware so we own port 0x60. The
 * firmware's i8042 driver polls on a timer and drains the output buffer,
 * which would steal our make/break codes; disconnecting it stops that. Only
 * the PS/2 keyboard is touched, so a USB keyboard keeps feeding con_in.
 * Returns true if a PS/2 keyboard was found and released. */
static bool claim_ps2_keyboard(void)
{
    static const efi_guid_t input_guid = EFI_SIMPLE_TEXT_INPUT_PROTOCOL_GUID;
    static const efi_guid_t dp_guid = EFI_DEVICE_PATH_PROTOCOL_GUID;

    efi_handle_t *handles = NULL;
    uint64_t count = 0;
    if (EFI_ERROR(efi_bs->locate_handle_buffer(ByProtocol, &input_guid, NULL,
                                               &count, &handles)) || !handles)
        return false;

    efi_disconnect_controller_t disconnect =
        (efi_disconnect_controller_t)efi_bs->disconnect_controller;

    bool claimed = false;
    for (uint64_t i = 0; i < count; i++)
    {
        efi_device_path_t *dp = NULL;
        if (EFI_ERROR(efi_bs->handle_protocol(handles[i], &dp_guid,
                                              (void **)&dp)) || !dp)
            continue;                   /* e.g. the virtual console input */
        if (is_ps2_keyboard(dp) && !EFI_ERROR(disconnect(handles[i], NULL, NULL)))
            claimed = true;
    }

    efi_bs->free_pool(handles);
    return claimed;
}

/* --- USB HID boot keyboard: the 8-byte report is the live key state --- */

#define USB_REPORT_LEN  8

static efi_usb_io_t *usb_kbd;       /* the keyboard interface we claimed */
static efi_handle_t usb_handle;     /* its handle, kept so we can hand it back */
static uint8_t usb_endpoint;        /* its interrupt IN endpoint address */
static uint8_t usb_poll_interval;   /* endpoint bInterval: ms between polls */
static uint64_t usb_packet_size;    /* endpoint max packet size (<= 8 here) */
static int usb_buttons;             /* buttons from the latest boot report */
static uint8_t usb_last_key;        /* last HID usage seen, for the debug menu */
static int usb_error_streak;        /* consecutive callback transfer errors */
static bool usb_failed;             /* give up on USB and let con_in take over */
static bool usb_got_report;         /* a report has arrived since we claimed */
static long usb_live_deadline;      /* hand back if none arrives by this tick */

#define USB_ERROR_LIMIT 8           /* that many errors in a row -> hand back */
#define USB_LIVENESS_TICKS (8 * HZ) /* claimed but silent this long -> hand back */

/* What the USB scan found, recorded so the debug menu can show it. One entry
 * per USB interface examined; 'res' says what we did with it:
 *   K claimed   - not HID   m HID, not a keyboard   e no interrupt endpoint
 *   d disconnect failed   b would not enter boot protocol   i async transfer refused
 *   . seen after we already had one */
#define USB_SCAN_MAX 8
static uint8_t usb_scan_cls[USB_SCAN_MAX];
static uint8_t usb_scan_sub[USB_SCAN_MAX];
static uint8_t usb_scan_pro[USB_SCAN_MAX];
static char    usb_scan_res[USB_SCAN_MAX];
static int     usb_scan_count;

/* HID keyboard usage id (usage page 7) -> button, mirroring the layout above.
 * Letters are 0x04='a'..0x1d='z'; the keypad is mapped as a second d-pad. */
static int usb_map(uint8_t code)
{
    switch (code)
    {
    case 0x52: return BUTTON_UP;
    case 0x51: return BUTTON_DOWN;
    case 0x50: return BUTTON_LEFT;
    case 0x4f: return BUTTON_RIGHT;
    case 0x28: case 0x58: return BUTTON_SELECT;     /* enter, keypad enter */
    case 0x29: case 0x2a: return BUTTON_BACK;       /* esc, backspace */
    case 0x2b: case 0x10: return BUTTON_MENU;       /* tab, m */
    case 0x2c: case 0x13: return BUTTON_PLAY;       /* space, p */
    case 0x2e: case 0x4b: return BUTTON_VOL_UP;     /* = +, page up */
    case 0x2d: case 0x4e: return BUTTON_VOL_DOWN;   /* - _, page down */
    case 0x2f: case 0x36: case 0x4a: return BUTTON_PREV;  /* [, comma, home */
    case 0x30: case 0x37: case 0x4d: return BUTTON_NEXT;  /* ], dot, end */
    case 0x14: case 0x43: return BUTTON_POWER;      /* q, f10 */
    case 0x60: return BUTTON_UP;                    /* keypad 8 */
    case 0x5a: return BUTTON_DOWN;                  /* keypad 2 */
    case 0x5c: return BUTTON_LEFT;                  /* keypad 4 */
    case 0x5e: return BUTTON_RIGHT;                 /* keypad 6 */
    default:   return 0;
    }
}

/* Decode an 8-byte boot report (modifier, reserved, then up to six keycodes)
 * into the live button mask: the report is the full set of pressed keys. */
static void usb_apply_report(const uint8_t *report, uint64_t len)
{
    int mask = 0;
    for (uint64_t i = 2; i < len && i < USB_REPORT_LEN; i++)
    {
        uint8_t code = report[i];
        if (code <= 0x03)               /* empty slot or roll-over error */
            continue;
        usb_last_key = code;
        mask |= usb_map(code);
    }
    int oldlevel = disable_irq_save();
    usb_buttons = mask;
    restore_irq(oldlevel);
}

/* The firmware's USB host-controller driver calls this from its own event
 * loop each time the keyboard's interrupt endpoint reports, so nothing on our
 * side ever blocks on a read. 'status' is nonzero only on a transfer error;
 * a run of those means this firmware will not feed us and we hand the keyboard
 * back (see input_thread). An all-released report is 'no keys', which
 * usb_apply_report decodes to a zero mask -- that is our key-release. */
static efi_status_t EFIAPI usb_report_cb(void *data, uint64_t len,
                                         void *context, uint32_t status)
{
    (void)context;
    if (status != 0)
    {
        if (++usb_error_streak >= USB_ERROR_LIMIT)
            usb_failed = true;
        return EFI_SUCCESS;             /* keep the transfer registered */
    }
    usb_error_streak = 0;
    usb_got_report = true;              /* the device is feeding us: trust it */
    if (data)
        usb_apply_report(data, len);
    return EFI_SUCCESS;
}

/* Hand a claimed keyboard back to the firmware (so con_in gets it again). */
static void reconnect_usb_keyboard(void)
{
    /* Cancel our async transfer first (IsNewTransfer = FALSE), as UsbKbDxe
     * does on stop, so the firmware driver can take the endpoint back. */
    if (usb_kbd && usb_endpoint)
        usb_kbd->async_interrupt_transfer(usb_kbd, usb_endpoint, 0, 0, 0,
                                          NULL, NULL);
    if (usb_handle)
    {
        efi_connect_controller_t connect =
            (efi_connect_controller_t)efi_bs->connect_controller;
        connect(usb_handle, NULL, NULL, 1);
    }
    int oldlevel = disable_irq_save();
    usb_kbd = NULL;
    usb_handle = NULL;
    usb_buttons = 0;
    restore_irq(oldlevel);
}

/* Find a USB HID boot keyboard, take it from the firmware and set it up for
 * direct polling. Returns true on success. */
static bool claim_usb_keyboard(void)
{
    static const efi_guid_t usbio_guid = EFI_USB_IO_PROTOCOL_GUID;

    efi_handle_t *handles = NULL;
    uint64_t count = 0;
    if (EFI_ERROR(efi_bs->locate_handle_buffer(ByProtocol, &usbio_guid, NULL,
                                               &count, &handles)) || !handles)
        return false;

    efi_disconnect_controller_t disconnect =
        (efi_disconnect_controller_t)efi_bs->disconnect_controller;
    efi_connect_controller_t connect =
        (efi_connect_controller_t)efi_bs->connect_controller;

    bool claimed = false;
    for (uint64_t i = 0; i < count; i++)
    {
        efi_usb_io_t *io = NULL;
        if (EFI_ERROR(efi_bs->handle_protocol(handles[i], &usbio_guid,
                                              (void **)&io)) || !io)
            continue;

        efi_usb_interface_descriptor_t ifd;
        if (EFI_ERROR(io->get_interface_descriptor(io, &ifd)))
            continue;

        /* record every interface for the debug menu */
        char *res = NULL;
        if (usb_scan_count < USB_SCAN_MAX)
        {
            int s = usb_scan_count++;
            usb_scan_cls[s] = ifd.interface_class;
            usb_scan_sub[s] = ifd.interface_subclass;
            usb_scan_pro[s] = ifd.interface_protocol;
            usb_scan_res[s] = '.';
            res = &usb_scan_res[s];
        }

        if (claimed)
            continue;                   /* already have a keyboard */

        /* Any HID keyboard, boot subclass or not; we confirm boot protocol
         * below before trusting the 8-byte boot report format. */
        if (ifd.interface_class != USB_CLASS_HID)
            { if (res) *res = '-'; continue; }
        if (ifd.interface_protocol != USB_PROTOCOL_KEYBOARD)
            { if (res) *res = 'm'; continue; }

        uint8_t ep = 0, interval = 0;
        uint64_t pktsize = USB_REPORT_LEN;
        for (int e = 0; e < ifd.num_endpoints; e++)
        {
            efi_usb_endpoint_descriptor_t epd;
            if (EFI_ERROR(io->get_endpoint_descriptor(io, e, &epd)))
                continue;
            if ((epd.attributes & USB_ENDPOINT_TYPE_MASK) == USB_ENDPOINT_INTERRUPT
                && (epd.endpoint_address & USB_ENDPOINT_DIR_IN))
            {
                ep = epd.endpoint_address;
                interval = epd.interval ? epd.interval : 10;
                pktsize = epd.max_packet_size ? epd.max_packet_size
                                              : USB_REPORT_LEN;
                if (pktsize > USB_REPORT_LEN)   /* a boot report is 8 bytes */
                    pktsize = USB_REPORT_LEN;
                break;
            }
        }
        if (!ep)
            { if (res) *res = 'e'; continue; }

        /* take the keyboard from the firmware's USB keyboard driver */
        if (EFI_ERROR(disconnect(handles[i], NULL, NULL)))
            { if (res) *res = 'd'; continue; }

        uint32_t st;
        uint8_t iface = ifd.interface_number;
        efi_usb_device_request_t req = { USB_HID_SET_REQ_TYPE,
                                         USB_HID_SET_PROTOCOL,
                                         USB_HID_BOOT_PROTOCOL, iface, 0 };
        io->control_transfer(io, &req, EfiUsbNoData, 100, NULL, 0, &st);

        /* Make sure it actually switched to boot protocol -- otherwise the
         * report format is unknown and we would misparse it. Reject only a
         * positive "report protocol" so devices that do not implement
         * GET_PROTOCOL still get their chance. */
        uint8_t proto = USB_HID_BOOT_PROTOCOL;
        efi_usb_device_request_t gp = { USB_HID_GET_REQ_TYPE,
                                        USB_HID_GET_PROTOCOL, 0, iface, 1 };
        if (!EFI_ERROR(io->control_transfer(io, &gp, EfiUsbDataIn, 100,
                                            &proto, 1, &st))
            && proto == USB_HID_REPORT_PROTOCOL)
        {
            if (res) *res = 'b';
            connect(handles[i], NULL, NULL, 1);
            continue;
        }

        req.request = USB_HID_SET_IDLE;
        req.value = 0;
        io->control_transfer(io, &req, EfiUsbNoData, 100, NULL, 0, &st);

        /* Hand the endpoint to the firmware's USB stack to poll for us, the
         * way edk2's UsbKbDxe does. Registering is non-blocking: it only
         * schedules the transfer, so a quirky controller can never wedge us
         * here. If the firmware refuses the request, give the keyboard back.
         * If it accepts but never actually calls us, the liveness timeout in
         * input_thread hands it back. */
        efi_status_t arc = io->async_interrupt_transfer(io, ep, 1, interval,
                                            pktsize, usb_report_cb, NULL);
        if (EFI_ERROR(arc))
        {
            if (res) *res = 'i';
            connect(handles[i], NULL, NULL, 1);
            continue;
        }

        if (res) *res = 'K';
        usb_kbd = io;
        usb_handle = handles[i];
        usb_endpoint = ep;
        usb_poll_interval = interval;
        usb_packet_size = pktsize;
        usb_got_report = false;
        usb_live_deadline = current_tick + USB_LIVENESS_TICKS;
        claimed = true;
    }

    efi_bs->free_pool(handles);
    return claimed;
}

static int map_scan_code(int scan)
{
    switch (scan)
    {
    case EFI_SCAN_UP:       return BUTTON_UP;
    case EFI_SCAN_DOWN:     return BUTTON_DOWN;
    case EFI_SCAN_LEFT:     return BUTTON_LEFT;
    case EFI_SCAN_RIGHT:    return BUTTON_RIGHT;
    case EFI_SCAN_ESC:      return BUTTON_BACK;
    case EFI_SCAN_PGUP:     return BUTTON_VOL_UP;
    case EFI_SCAN_PGDN:     return BUTTON_VOL_DOWN;
    case EFI_SCAN_HOME:     return BUTTON_PREV;
    case EFI_SCAN_END:      return BUTTON_NEXT;
    case EFI_SCAN_F10:      return BUTTON_POWER;
    default:                return 0;
    }
}

static int map_char(int c)
{
    if (c >= 'A' && c <= 'Z')
        c += 'a' - 'A';

    switch (c)
    {
    case '\r':
    case '\n':      return BUTTON_SELECT;
    case '\b':      return BUTTON_BACK;
    case 'm':
    case '\t':      return BUTTON_MENU;
    case ' ':
    case 'p':       return BUTTON_PLAY;
    case '+':
    case '=':       return BUTTON_VOL_UP;
    case '-':
    case '_':       return BUTTON_VOL_DOWN;
    case '[':
    case ',':       return BUTTON_PREV;
    case ']':
    case '.':       return BUTTON_NEXT;
    case 'q':       return BUTTON_POWER;
    default:        return 0;
    }
}

static void poll_keyboard(void)
{
    efi_simple_text_input_t *con_in = efi_system_table->con_in;
    efi_input_key_t key;

    while (!EFI_ERROR(con_in->read_key_stroke(con_in, &key)))
    {
        int btn = key.scan_code ? map_scan_code(key.scan_code)
                                : map_char(key.unicode_char);
        if (!btn)
            continue;

        bool is_long = key.unicode_char >= 'A' && key.unicode_char <= 'Z';
        bool is_repeat = (btn == held_button);
        long hold = is_long ? LONG_TICKS
                            : (is_repeat ? REPEAT_TICKS : TAP_TICKS);

        int oldlevel = disable_irq_save();
        held_button = btn;
        release_tick = current_tick + hold;
        restore_irq(oldlevel);
    }

    if (held_button && TIME_AFTER(current_tick, release_tick))
        held_button = 0;
}

static void input_thread(void)
{
    while (1)
    {
        if (input_mode == INPUT_USB)
        {
            /* The firmware feeds usb_report_cb on its own; we only watch for
             * trouble. A keyboard we claimed that never delivers a report is
             * no use to us and has been taken from con_in, so give it back
             * before the user is stranded with dead keys. */
            if (!usb_got_report && TIME_AFTER(current_tick, usb_live_deadline))
                usb_failed = true;
            if (usb_failed)             /* give the keyboard back to con_in */
            {
                reconnect_usb_keyboard();
                input_mode = INPUT_CON;
            }
        }
        else if (input_mode == INPUT_PS2)
            poll_ps2();

        poll_keyboard();                /* con_in: always polled as a safety net
                                           for any keyboard we did not take over */
        sleep(1);
    }
}

void button_init_device(void)
{
    if (claim_usb_keyboard())
        input_mode = INPUT_USB;
    else if (claim_ps2_keyboard())
        input_mode = INPUT_PS2;
    else
        input_mode = INPUT_CON;

    uefi_serial_printf("button: %s\n", uefi_input_mode_name());

    create_thread(input_thread, input_stack, sizeof(input_stack), 0,
                  input_thread_name IF_PRIO(, PRIORITY_USER_INTERFACE)
                  IF_COP(, CPU));
}

int button_read_device(void)
{
    int btn = held_button;              /* con_in is always polled */
    if (input_mode == INPUT_USB)
        btn |= usb_buttons;
    else if (input_mode == INPUT_PS2)
        btn |= ps2_buttons;
    return btn;
}

const char *uefi_input_mode_name(void)
{
    switch (input_mode)
    {
    case INPUT_USB: return "USB HID (make/break)";
    case INPUT_PS2: return "PS/2 (make/break)";
    default:        return "EFI console (no release)";
    }
}

int uefi_input_last_scancode(void)
{
    return input_mode == INPUT_USB ? usb_last_key : ps2_last_raw;
}

int uefi_usb_scan_count(void)
{
    return usb_scan_count;
}

bool uefi_usb_scan_get(int i, int *cls, int *sub, int *pro, int *res)
{
    if (i < 0 || i >= usb_scan_count)
        return false;
    *cls = usb_scan_cls[i];
    *sub = usb_scan_sub[i];
    *pro = usb_scan_pro[i];
    *res = usb_scan_res[i];
    return true;
}
