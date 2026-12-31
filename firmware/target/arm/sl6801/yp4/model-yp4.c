/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The YP4, M7 and D30 run the same chip with other panels, pads and power
 * outputs, and nothing readable tells them apart. An installer's flag does
 * (board-flag-yp3.h). A build that finds another player's flag starts only
 * USB, dark: it says so in its USB product name and takes the host's request
 * for download mode (usb_core.c). Without a host it switches off. */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "power.h"
#include "usb.h"
#include "usb_core.h"
#include "usb_drv.h"
#include "usb-target.h"
#include "usb_ch9.h"
#include "appevents.h"
#include "sl6801.h"
#include "dev-yp3.h"
#include "model-yp4.h"

#define NOR(offset)     (SL6801_XIP_BASE + (offset))    /* its XIP address */

/* Zeros on stock players; no stock firmware or boot loader writes it in a
 * normal start (Y4-F-0246) */
#define BOARD_FLAG      ((const volatile uint8_t *)NOR(0x3f7000u))

/* The stock partition table: at the boot header's word 0x20; its first entry
 * is FIRM: name, offset, length (Y4-F-0008) */
#define TABLE_OFFSET    (*(const volatile uint32_t *)NOR(0x20u))
#define TABLE_FIRM_LEN  0x18u
#define TABLE_LAST      0xf000u

enum sl6806_model { MODEL_YP4, MODEL_M7, MODEL_D30 };
#ifdef M7_SL6806
#define THIS_MODEL MODEL_M7
#elif defined(D30_SL6806)
#define THIS_MODEL MODEL_D30
#else
#define THIS_MODEL MODEL_YP4
#endif

static const struct { char id[16]; enum sl6806_model board; } flag_ids[] = {
    { "yp4", MODEL_YP4 },
    { "m7",  MODEL_M7 },
    { "d30", MODEL_D30 },
};
#include "board-flag-yp3.h"

static struct board_flag flag;
static uint32_t table_len;
static int model = -1;          /* the flag in use names it */

void sl6806_model_read(void)
{
    uint32_t table = TABLE_OFFSET;
    if (table && table <= TABLE_LAST && !(table & 0xfffu))
        table_len = *(const volatile uint32_t *)NOR(table + TABLE_FIRM_LEN);
    model = board_flag(table_len, &flag);
    if (!flag.ignored || strcmp(flag.ignored, "none"))
        dev_log("model flag: %s, how %u%s%s", flag.id, flag.how,
                flag.ignored ? ", ignored: " : "",
                flag.ignored ? flag.ignored : "");
}

const struct board_flag *sl6806_model_flag(void)
{
    return &flag;
}

uint32_t sl6806_table_len(void)
{
    return table_len;
}

#ifdef SL6806_REFUSE_OTHER_MODEL
bool sl6806_other_model(void)
{
    return model >= 0 && model != THIS_MODEL;
}
#endif

bool usb_only_start(void)
{
    return sl6806_other_model();
}

#ifdef SL6806_REFUSE_OTHER_MODEL
#define NO_HOST_TICKS   (30 * HZ)

#ifdef M7_SL6806
#define THIS_BUILD u"Rockbox: M7 build on "
#elif defined(D30_SL6806)
#define THIS_BUILD u"Rockbox: D30 build on "
#else
#define THIS_BUILD u"Rockbox: YP4 build on "
#endif
static const struct usb_string_descriptor
    on_yp4 = USB_STRING_INITIALIZER(THIS_BUILD u"a YP4"),
    on_m7 = USB_STRING_INITIALIZER(THIS_BUILD u"an M7"),
    on_d30 = USB_STRING_INITIALIZER(THIS_BUILD u"a D30");
static const struct usb_string_descriptor *const products[] = {
    [MODEL_YP4] = &on_yp4, [MODEL_M7] = &on_m7, [MODEL_D30] = &on_d30,
};

static void no_disk(unsigned short id, void *data)
{
    (void)id;
    *(int *)data = USB_MODE_CHARGE;
}

void sl6806_other_model_run(void)
{
#ifdef YP3_DEV
    dev_usb_enabled = true;     /* whatever the run config says */
#endif
    usb_core_set_product(products[model]);
    dev_log("another player's flag: only USB starts");
    add_event(SYS_EVENT_USB_INSERTED, no_disk);
    usb_init();
    usb_start_monitoring();

    /* A host starts a frame each millisecond; a charger or no cable: none */
    long seen = current_tick;
    unsigned frame = usb_drv_frame();
    while (TIME_BEFORE(current_tick, seen + NO_HOST_TICKS)) {
        sleep(HZ / 4);
        if (frame != usb_drv_frame()) {
            frame = usb_drv_frame();
            seen = current_tick;
        }
    }
    dev_log("no USB host for %d s: off", NO_HOST_TICKS / HZ);
    power_off();
    while (1);
}
#endif
