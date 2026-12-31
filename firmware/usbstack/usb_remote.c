/* SPDX-License-Identifier: GPL-2.0-or-later */
/* USB HID: one interface, and a report each for the keyboard, the media keys
 * and the mouse. See usb_remote.h. */
#include <string.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "usb.h"
#include "usb_core.h"
#include "usb_drv.h"
#include "usb_class_driver.h"
#include "usb_hid_def.h"
#include "usb_remote.h"

#define REPORTS         8       /* waiting at most */
#define REPORT_LONGEST  8       /* aligned, too: each is sent where it is */

enum { ID_KEYS = 1, ID_MEDIA, ID_MOUSE, ID_END };

struct __attribute__((packed)) hid_descriptor
{
    uint8_t length, type;
    uint16_t version;
    uint8_t country, count, report_type;
    uint16_t report_length;
};

static const uint8_t report_descriptor[] =
{
    0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, /* a keyboard */
    0x85, ID_KEYS,
    0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, /* the modifiers, a bit each */
    0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
    0x19, 0x00, 0x29, 0x65,             /* and one key */
    0x15, 0x00, 0x25, 0x65, 0x75, 0x08, 0x95, 0x01, 0x81, 0x00,
    0xc0,

    0x05, 0x0c, 0x09, 0x01, 0xa1, 0x01, /* a media remote */
    0x85, ID_MEDIA,
    0x19, 0x00, 0x2a, 0xff, 0x03,       /* one usage of 0 to 0x3ff */
    0x15, 0x00, 0x26, 0xff, 0x03, 0x75, 0x10, 0x95, 0x01, 0x81, 0x00,
    0xc0,

    0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, /* a mouse */
    0x85, ID_MOUSE,
    0x09, 0x01, 0xa1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x03, /* three buttons, a bit each */
    0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x03, 0x81, 0x02,
    0x75, 0x05, 0x95, 0x01, 0x81, 0x03, /* the rest of that byte */
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38, /* x, y and the wheel, */
    0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06, /* moved by */
    0xc0, 0xc0,
};

static struct usb_class_driver_ep_allocation endpoints[1] =
{
    { .type = USB_ENDPOINT_XFER_INT, .dir = DIR_IN, .optional = false,
      .mps = -1 },
};

/* Sent from here, so where the USB controller can read it */
static uint8_t queue[REPORTS][REPORT_LONGEST] USB_DEVBSS_ATTR
    __attribute__((aligned(4)));
static uint8_t lengths[REPORTS];
static int first;
static volatile int count;
static bool sending;            /* the first one */

static bool is_open;
static volatile bool connected; /* a computer has set us up */
static unsigned held;           /* a bit for each report ID */
static unsigned letting_go;     /* of these, as soon as there is room */
static int our_interface;

/* ---- Sending; interrupts are off in all of it ---- */

static void send_first(void)
{
    if (!connected || sending || count == 0)
        return;
    /* if it fails, the next call tries again: it may be a release */
    sending = usb_drv_send_nonblocking(endpoints[0].ep, queue[first],
                                       lengths[first]) == 0;
}

static bool put(int id, bool holds, const uint8_t *data, int length)
{
    int last = (first + count) % REPORTS;

    if (!connected || count == REPORTS)
        return false;
    queue[last][0] = id;
    memcpy(&queue[last][1], data, length);
    lengths[last] = length + 1;
    count++;
    held = holds ? held | 1u << id : held & ~(1u << id);
    send_first();
    return true;
}

static void let_go(void)
{
    static const uint8_t nothing[REPORT_LONGEST];
    static const uint8_t data_length[ID_END] =
        { [ID_KEYS] = 2, [ID_MEDIA] = 2, [ID_MOUSE] = 4 };

    for (int id = ID_KEYS; id < ID_END; id++)
        if (letting_go & 1u << id && put(id, false, nothing, data_length[id]))
            letting_go &= ~(1u << id);
}

/* A computer that comes or goes knows of nothing held */
static void start_over(bool now_connected)
{
    int level = disable_irq_save();

    connected = now_connected;
    first = count = 0;
    sending = false;
    held = letting_go = 0;
    restore_irq(level);
}

/* ---- For plugins ---- */

static bool send(int id, bool holds, const uint8_t *data, int length)
{
    int level = disable_irq_save();
    bool taken = is_open && put(id, holds, data, length);

    restore_irq(level);
    return taken;
}

bool usb_remote_key(uint8_t mods, uint8_t key)
{
    uint8_t data[] = { mods, key };
    return send(ID_KEYS, mods || key, data, sizeof(data));
}

bool usb_remote_media(uint16_t usage)
{
    uint8_t data[] = { usage & 0xff, usage >> 8 };
    return send(ID_MEDIA, usage != 0, data, sizeof(data));
}

bool usb_remote_mouse(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel)
{
    uint8_t data[] = { buttons, dx, dy, wheel };
    return send(ID_MOUSE, buttons != 0, data, sizeof(data));
}

void usb_remote_open(void)
{
    if (is_open)
        return;
    is_open = true;
    usb_reconnect();
}

void usb_remote_close(void)
{
    long until = current_tick + HZ / 2;
    int level;

    if (!is_open)
        return;
    level = disable_irq_save();
    is_open = false;
    letting_go = held;
    let_go();
    restore_irq(level);
    while (connected && count > 0 && TIME_BEFORE(current_tick, until))
        sleep(1);
    /* for power still, until the cable has been out: no sudden storage */
    usb_reconnect();
}

enum usb_remote_state usb_remote_state(void)
{
    if (!usb_inserted())
        return USB_REMOTE_UNPLUGGED;
    return connected ? USB_REMOTE_UP : USB_REMOTE_WAITING;
}

bool usb_remote_is_open(void) { return is_open; }

/* ---- For the USB stack ---- */

static struct hid_descriptor hid_descriptor(void)
{
    return (struct hid_descriptor) {
        .length = sizeof(struct hid_descriptor), .type = USB_DT_HID,
        .version = USB_HID_VER, .count = 1, .report_type = USB_DT_REPORT,
        .report_length = sizeof(report_descriptor),
    };
}

static int set_first_interface(int interface)
{
    our_interface = interface;
    return interface + 1;
}

static int get_config_descriptor(unsigned char *dest, int max_packet_size)
{
    unsigned char *begin = dest;
    struct usb_interface_descriptor interface = {
        .bLength = sizeof(interface), .bDescriptorType = USB_DT_INTERFACE,
        .bInterfaceNumber = our_interface, .bNumEndpoints = 1,
        .bInterfaceClass = USB_CLASS_HID,
    };
    struct hid_descriptor hid = hid_descriptor();
    struct usb_endpoint_descriptor endpoint = {
        .bLength = sizeof(endpoint), .bDescriptorType = USB_DT_ENDPOINT,
        .bEndpointAddress = endpoints[0].ep,
        .bmAttributes = USB_ENDPOINT_XFER_INT,
        .wMaxPacketSize = MIN(max_packet_size, 64),
        .bInterval = 8,                 /* ms, at full speed */
    };

    PACK_DATA(&dest, interface);
    PACK_DATA(&dest, hid);
    PACK_DATA(&dest, endpoint);
    return dest - begin;
}

static void init(void) { start_over(false); }
static void disconnect(void) { start_over(false); }

static int init_connection(void)
{
    start_over(true);
    return 0;
}

static void transfer_complete(int ep, int dir, int status, int length)
{
    int level;

    (void)ep;
    (void)length;
    if (dir != USB_DIR_IN)
        return;
    level = disable_irq_save();
    if (sending)
    {
        sending = false;
        if (status == 0)
        {
            first = (first + 1) % REPORTS;
            count--;
        }
        let_go();
        send_first();
    }
    restore_irq(level);
}

static bool answer(unsigned char *dest, const void *data, size_t size)
{
    memcpy(dest, data, size);
    usb_core_control_response(USB_CONTROL_ACK, dest, size);
    return true;
}

static bool control_request(struct usb_ctrlrequest *request, uint8_t *data,
                            size_t data_size)
{
    struct hid_descriptor hid = hid_descriptor();

    (void)data_size;
    if ((request->bRequestType & USB_TYPE_MASK) == USB_TYPE_STANDARD
        && request->bRequest == USB_REQ_GET_DESCRIPTOR)
    {
        if (request->wValue >> 8 == USB_DT_HID)
            return answer(data, &hid, sizeof(hid));
        if (request->wValue >> 8 == USB_DT_REPORT)
            return answer(data, report_descriptor, sizeof(report_descriptor));
    }
    if ((request->bRequestType & USB_TYPE_MASK) == USB_TYPE_CLASS
        && request->bRequest == USB_HID_SET_IDLE)
    {
        usb_core_control_response(USB_CONTROL_ACK, NULL, 0);
        return true;
    }
    return false;
}

struct usb_class_driver usb_cdrv_remote =
{
    .config = 1,
    .ep_allocs_size = ARRAYLEN(endpoints),
    .ep_allocs = endpoints,
    .set_first_interface = set_first_interface,
    .get_config_descriptor = get_config_descriptor,
    .init_connection = init_connection,
    .init = init,
    .disconnect = disconnect,
    .transfer_complete = transfer_complete,
    .control_request = control_request,
};
