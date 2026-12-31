/* SPDX-License-Identifier: GPL-2.0-or-later */
/* firmware/usbstack/usb_remote.c with a computer made up here */
#include <stdio.h>
#include <stdlib.h>
#include "fake_usb.h"
#include "usb_class_driver.h"
#include "usb_hid_def.h"
#include "usb_remote.h"

#define CHECK(what) do { if (!(what)) { \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #what); exit(1); } } while (0)

extern struct usb_class_driver usb_cdrv_remote;
#define driver usb_cdrv_remote

enum { KEYS = 1, MEDIA, MOUSE };

long current_tick;
static int irq_off, reconnects;
static bool plugged, refuse, deaf;
static uint8_t *on_the_way;     /* handed over, not taken yet */
static int on_the_way_length;
static uint8_t got[64][8];
static int got_length[64], got_count;
static uint8_t answered[512];
static int answered_length;

int disable_irq_save(void) { return irq_off++; }
void restore_irq(int level) { irq_off = level; }
bool usb_inserted(void) { return plugged; }

int usb_drv_send_nonblocking(int endpoint, void *data, int length)
{
    CHECK(endpoint == 0x82 && irq_off);
    CHECK(((uintptr_t)data & 3) == 0);
    if (refuse)
        return -1;
    CHECK(!on_the_way);
    on_the_way = data;
    on_the_way_length = length;
    return 0;
}

void usb_core_control_response(int ack, void *data, int length)
{
    CHECK(ack == USB_CONTROL_ACK);
    if (length)
        memcpy(answered, data, length);
    answered_length = length;
}

/* The computer asks for one report */
static bool take(void)
{
    if (!on_the_way)
        return false;
    memcpy(got[got_count], on_the_way, on_the_way_length);
    got_length[got_count++] = on_the_way_length;
    on_the_way = NULL;
    driver.transfer_complete(0x82, USB_DIR_IN, 0, on_the_way_length);
    return true;
}

static void take_all(void) { while (take()) { } }
void sleep(int ticks) { current_tick += ticks; if (!deaf) take(); }

static void connect(void)
{
    plugged = true;
    driver.init();
    driver.ep_allocs[0].ep = 0x82;
    CHECK(driver.set_first_interface(0) == 1);
    CHECK(driver.init_connection() == 0);
}

static void unplug(void)
{
    driver.disconnect();
    on_the_way = NULL;
    plugged = false;
}

void usb_reconnect(void)
{
    reconnects++;
    if (!plugged)
        return;
    unplug();
    connect();
}

static void begin(void)
{
    got_count = 0;
    refuse = deaf = false;
    connect();
    usb_remote_open();
    CHECK(usb_remote_state() == USB_REMOTE_UP);
}

static void in_order(void)
{
    begin();
    CHECK(usb_remote_key(2, 0x4e) && usb_remote_key(0, 0));
    CHECK(usb_remote_media(0x23a) && usb_remote_media(0));
    CHECK(usb_remote_mouse(1, -5, 7, -1));
    take_all();
    static const uint8_t want[][5] = {
        { KEYS, 2, 0x4e }, { KEYS }, { MEDIA, 0x3a, 2 }, { MEDIA },
        { MOUSE, 1, 251, 7, 255 },
    };
    CHECK(got_count == 5);
    for (int i = 0; i < 5; i++)
        CHECK(!memcmp(got[i], want[i], got_length[i]));
    usb_remote_close();
    CHECK(got_count == 6 && got[5][0] == MOUSE && got[5][1] == 0);
}

static void full_queue(void)
{
    int taken = 0;

    begin();
    CHECK(usb_remote_media(0xe9));
    while (usb_remote_key(0, 4))
        CHECK(++taken < 100);
    CHECK(taken == 7);
    CHECK(!usb_remote_key(0, 0));       /* the caller's to repeat */
    usb_remote_close();                 /* it doesn't: we do, both */
    CHECK(got_count == 10);
    CHECK(got[8][0] == KEYS && got[8][2] == 0);
    CHECK(got[9][0] == MEDIA && got[9][1] == 0);
}

static void a_send_that_fails(void)
{
    begin();
    refuse = true;
    CHECK(usb_remote_key(0, 5));
    refuse = false;
    CHECK(usb_remote_key(0, 0));
    take_all();
    CHECK(got_count == 2 && got[0][2] == 5 && got[1][2] == 0);
    usb_remote_close();
    CHECK(got_count == 2);              /* nothing was held */
}

static void unplugged(void)
{
    begin();
    CHECK(usb_remote_key(0, 5));
    unplug();
    CHECK(usb_remote_state() == USB_REMOTE_UNPLUGGED);
    CHECK(!usb_remote_key(0, 6));
    connect();
    CHECK(!take());                     /* nothing old arrives */
    CHECK(usb_remote_key(0, 7));
    take_all();
    CHECK(got_count == 1 && got[0][2] == 7);
    deaf = true;                        /* close must end all the same */
    CHECK(usb_remote_key(0, 8));
    long before = current_tick;
    usb_remote_close();
    CHECK(current_tick - before <= HZ);
    CHECK(!usb_remote_key(0, 9));
}

/* Bits of input per report ID, by the descriptor; its own numbers, too */
static void descriptors(void)
{
    uint8_t config[64], *data = answered;
    int bits[4] = { 0 }, id = 0, size = 0, times = 0, depth = 0, total;
    struct usb_ctrlrequest request = { 0x81, USB_REQ_GET_DESCRIPTOR,
                                       USB_DT_REPORT << 8, 0, 255 };
    begin();
    total = driver.get_config_descriptor(config, 64);
    CHECK(total == 9 + 9 + 7 && config[0] == 9 && config[9] == 9);
    CHECK(config[18] == 7 && config[20] == 0x82);
    CHECK(driver.control_request(&request, answered, sizeof(answered)));
    CHECK(answered_length == config[16] + config[17] * 256);
    for (int i = 0; i < answered_length; )
    {
        int length = (data[i] & 3) == 3 ? 4 : data[i] & 3;
        int value = length ? data[i + 1] : 0;
        switch (data[i] & 0xfc)
        {
        case 0x84: id = value; break;
        case 0x74: size = value; break;
        case 0x94: times = value; break;
        case 0x80: bits[id] += size * times; break;
        case 0xa0: depth++; break;
        case 0xc0: depth--; break;
        }
        i += 1 + length;
        CHECK(i <= answered_length);
    }
    CHECK(depth == 0);
    CHECK(bits[KEYS] == 16 && bits[MEDIA] == 16 && bits[MOUSE] == 32);
    usb_remote_key(0, 4), usb_remote_media(1), usb_remote_mouse(1, 0, 0, 0);
    take_all();
    for (int i = 0; i < got_count; i++)
        CHECK(got_length[i] * 8 == 8 + bits[got[i][0]]);
    usb_remote_close();
}

int main(void)
{
    in_order();
    full_queue();
    a_send_that_fails();
    unplugged();
    descriptors();
    CHECK(irq_off == 0);
    printf("ok     USB remote: order, full queue, releases, descriptors\n");
    return 0;
}
