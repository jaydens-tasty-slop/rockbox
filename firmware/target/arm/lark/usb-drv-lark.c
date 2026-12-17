/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Lark USB device controller: EP0 and four bulk endpoints, full or high
 * speed, every packet moved by the CPU. Register facts: the table below.
 * OUT is host to device.
 *
 * The controller reports one interrupt source at a time through a vector
 * register. EP0 has its own data buffers and finishes the status stage
 * itself once told to; it also answers SET_ADDRESS on its own.
 *
 * NOT FROM A DATASHEET: the register map and set-up values were found in
 * the TS17's bring-up (analysis of the stock firmware, and measurement);
 * what is marked not decoded is unverified.
 */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "usb.h"
#include "usb_ch9.h"
#include "usb_core.h"
#include "usb_drv.h"
#include "nvic-arm.h"
#include "gpio-lark.h"
#include "devlog.h"
#include <string.h>

#define REG8(o)             (*(volatile uint8_t *)(LARK_USB_BASE + (o)))
#define REG16(o)            (*(volatile uint16_t *)(LARK_USB_BASE + (o)))
#define REG32(o)            (*(volatile uint32_t *)(LARK_USB_BASE + (o)))

/* EP0 */
#define EP0_OUTCNT          REG8(0x000)     /* bytes received; write 0 to arm */
#define EP0_INCNT           REG8(0x001)     /* write: send this many */
#define EP0_CS              REG8(0x002)
#define EP0_CS_STALL        (1u << 0)
#define EP0_CS_STATUS       (1u << 1)       /* complete the status stage */
#define EP0_CS_IN_BUSY      (1u << 2)
#define EP0_CS_OUT_BUSY     (1u << 3)
#define EP0_IN_BUF          0x100
#define EP0_OUT_BUF         0x140
#define SETUP_BUF           0x180
#define EP0_MPS             64

/* Endpoints 1..4 */
#define OUTCNT(n)           REG16(0x000 + 8 * (n))
#define OUTCON(n)           REG8(0x002 + 8 * (n))
#define OUTCS(n)            REG8(0x003 + 8 * (n))
#define INCNT(n)            REG16(0x004 + 8 * (n))
#define INCON(n)            REG8(0x006 + 8 * (n))
#define INCS(n)             REG8(0x007 + 8 * (n))
#define CON_VALID           (1u << 7)
#define CON_STALL           (1u << 6)
#define CON_TYPE(t)         ((t) << 2)      /* USB transfer type; one buffer */
#define CS_BUSY             (1u << 1)       /* the buffer is the hardware's */
#define FIFO(n)             (0x080 + 4 * (n))
#define OUT_MAXPKT(n)       REG16(0x1e0 + 2 * (n))
#define IN_MAXPKT(n)        REG16(0x3e0 + 2 * (n))
#define OUT_START(n)        REG32(0x300 + 4 * (n))
#define IN_START(n)         REG32(0x340 + 4 * (n))
#define EP_CONFIG           REG8(0x1a8)     /* n, | EP_IN: configured */
#define EP_RESET            REG8(0x1a2)     /* n, | EP_IN; then the bits below */
#define EP_IN               0x10u
#define EP_RESET_TOGGLE     0x20u
#define EP_RESET_FIFO       0x40u

/* Interrupts: per-endpoint bits are 1 << n, pending bits write 1 to clear */
#define EPS_BULK            (((1u << USB_NUM_ENDPOINTS) - 1) & ~1u)  /* 1..4 */
#define IN_PEND             REG8(0x188)
#define OUT_PEND            REG8(0x18a)
#define USB_PEND            REG8(0x18c)
#define IN_NAK_PEND         REG8(0x190)
#define OUT_NAK_PEND        REG8(0x191)
#define IN_IE               REG8(0x194)
#define OUT_IE              REG8(0x196)
#define USB_IE              REG8(0x198)
#define USB_IRQ_SETUP       (1u << 0)
#define USB_IRQ_SOF         (1u << 1)
#define USB_IRQ_SUSPEND     (1u << 3)
#define USB_IRQ_RESET       (1u << 4)
#define USB_IRQ_HS          (1u << 5)       /* high speed negotiated */
#define VECTOR              REG8(0x1a0)
#define V_SETUP             0x00
#define V_SOF               0x04
#define V_SUSPEND           0x0c
#define V_RESET             0x10
#define V_HS                0x14
#define V_IN(n)             (0x18 + 0xc * (n))
#define V_OUT(n)            (0x1c + 0xc * (n))
#define V_OTG               0xd8
#define V_IN_NAK            0xe0
#define V_OUT_NAK           0xe4
#define V_RESUME            0xe6
#define V_EC                0xec            /* not decoded; cleared ... */
#define V_EC_PEND           REG8(0x401)     /* ... by writing this back */
#define V_F0                0xf0            /* not decoded; cleared ... */
#define V_F0_PEND           REG8(0x402)     /* ... by endpoints 1-4's bits here */
#define V_F0_IE             REG8(0x403)     /* ... and 0 here */
#define CONNECT             REG8(0x1a3)
#define CONNECT_OFF         (1u << 6)
#define OTG_PEND            REG8(0x1bc)
#define OTG_STATE           REG8(0x1bd)
#define OTG_IE              REG8(0x1c0)
#define OTG_IRQ_STATE       (1u << 4)
#define OTG_PERIPHERAL      9               /* a host has us as its device */
#define LOWPOWER            REG8(0x400)
#define LOWPOWER_WAKE       (1u << 7)       /* write 1 to clear */
#define LOWPOWER_SETUP      (1u << 3)       /* set at bring-up */
#define LOWPOWER_RESUMED    (1u << 5)
#define LOWPOWER_KEEP       0x0fu           /* the bits a write keeps */
#define LOWPOWER_BIT1       (1u << 1)       /* cleared after a resume */

/* Bring-up (values not decoded) and the PHY's register port */
#define PHY_CTL0            REG8(0x420)
#define PHY_CTL1            REG8(0x421)
#define PHY_BUSY            REG8(0x422)     /* bit 0: settling after reset */
#define PHY_POWER           REG8(0x423)
#define PHY_CTL6            REG8(0x426)
#define PHY_CTL8            REG8(0x428)
#define PHY_ADDR            REG8(0x424)
#define PHY_DATA            REG8(0x425)
#define PHY_ADDR_KEEP       0x80u
#define PHY_ADDR_LATCH      0x10u

/* The PHY's set-up writes: the first one settles for 10 us */
static const struct { uint8_t reg, val; } phy_setup[] = {
    { 0xe1, 0x63 },
    { 0x84, 0x1a }, { 0xe7, 0x0b }, { 0xe7, 0x0f }, { 0xe3, 0x1e },
    { 0xe2, 0x8c }, { 0x91, 0x06 },
};

/* The 8 KiB endpoint buffer space: start of each endpoint's area */
static const uint16_t out_start[USB_NUM_ENDPOINTS] =
    { 0, 0x1000, 0x0800, 0x1400, 0x1800 };
static const uint16_t in_start[USB_NUM_ENDPOINTS] =
    { 0, 0x0000, 0x1200, 0x1600, 0x1c00 };

struct xfer {
    uint8_t *buf;
    int len;
    int done;
    int last;           /* IN: the packet in flight */
    int mps;
    bool active;
    bool final;         /* EP0 IN: the packet in flight ends the data stage */
    bool zlp;           /* EP0 IN: end with a zero-length packet */
    bool blocking;
    int status;
    struct semaphore sem;
};

struct usb_drv_ep_spec usb_drv_ep_specs[USB_NUM_ENDPOINTS];
uint8_t usb_drv_ep_specs_flags = 0;

static struct xfer xfers[USB_NUM_ENDPOINTS][2];     /* [ep][DIR_OUT/DIR_IN] */
static bool running;
static bool high_speed;
static bool ep0_out_held;       /* EP0 OUT data waits in its buffer */
static uint16_t ep0_wlength;

static void phy_write(uint8_t reg, uint8_t val)
{
    uint8_t keep = PHY_ADDR & PHY_ADDR_KEEP;
    uint8_t lo = keep | (reg & 0xf), hi = keep | (reg >> 4);
    const uint8_t seq[] = { lo | PHY_ADDR_LATCH, lo, lo | PHY_ADDR_LATCH,
                            hi | PHY_ADDR_LATCH, hi, hi | PHY_ADDR_LATCH };
    PHY_DATA = val;
    for (unsigned i = 0; i < ARRAYLEN(seq); i++) {
        PHY_ADDR = seq[i];
        udelay(1);
    }
}

/* Both resets, then the PHY's power-up; with the clock on */
static void controller_reset(void)
{
    lark_module_reset(LARK_RESET_USB2);
    lark_module_reset(LARK_MODULE_USB);
    uint8_t old = PHY_CTL8;
    PHY_POWER = 0xc0;
    udelay(10);
    PHY_CTL6 = 0x80;
    PHY_CTL8 = (old & 0x80) | 0x50;
    udelay(10);
    for (int i = 0; PHY_BUSY & 1; i++) {
        if (i == 10000) {
            dev_log("usb: PHY still busy after reset");
            break;
        }
        udelay(1);
    }
}

static void controller_off(void)
{
    controller_reset();
    phy_write(0xe7, 0);
    PHY_POWER = 0;
    PHY_CTL8 &= ~0x40;
    lark_module_clock(LARK_MODULE_USB, false);
}

static void ep_reset(int n, bool in, uint8_t what)
{
    EP_RESET = n | (in ? EP_IN : 0);
    if (what & EP_RESET_FIFO)
        EP_RESET |= EP_RESET_FIFO;
    if (what & EP_RESET_TOGGLE)
        EP_RESET |= EP_RESET_TOGGLE;
}

static void complete(int ep, int dir, int status, int len)
{
    struct xfer *x = &xfers[ep][dir];
    x->active = false;
    x->status = status;
    if (x->blocking) {
        x->blocking = false;
        semaphore_release(&x->sem);
    }
    usb_core_transfer_complete(ep, dir == DIR_IN ? USB_DIR_IN : USB_DIR_OUT,
                               status, len);
}

/* Drops a transfer without telling the core; a blocked caller gets -1 */
static void cancel(int ep, int dir)
{
    struct xfer *x = &xfers[ep][dir];
    x->active = false;
    x->status = -1;
    if (x->blocking) {
        x->blocking = false;
        semaphore_release(&x->sem);
    }
}

static void cancel_ep0(void)
{
    cancel(EP_CONTROL, DIR_IN);
    cancel(EP_CONTROL, DIR_OUT);
    ep0_out_held = false;
}

/* FIFO ports take words, then the trailing bytes */
static void fifo_write(int n, const uint8_t *p, int len)
{
    volatile uint32_t *f32 = &REG32(FIFO(n));
    volatile uint8_t *f8 = &REG8(FIFO(n));
    for (; len >= 4; len -= 4, p += 4) {
        uint32_t w;
        memcpy(&w, p, 4);
        *f32 = w;
    }
    while (len--)
        *f8 = *p++;
}

static void fifo_read(int n, uint8_t *p, int len, int count)
{
    volatile uint32_t *f32 = &REG32(FIFO(n));
    volatile uint8_t *f8 = &REG8(FIFO(n));
    int words = count / 4;
    for (int i = 0; i < words; i++) {
        uint32_t w = *f32;
        int k = MIN(len, 4);
        if (k > 0) {
            memcpy(p, &w, k);
            p += k;
            len -= k;
        }
    }
    for (int i = words * 4; i < count; i++) {
        uint8_t b = *f8;
        if (len > 0) {
            *p++ = b;
            len--;
        }
    }
}

static bool wait_clear(volatile uint8_t *reg, uint8_t bits)
{
    for (int i = 0; *reg & bits; i++) {
        if (i == 1000)
            return false;
        udelay(1);
    }
    return true;
}

/* EP0 */

static void ep0_in_load(struct xfer *x)
{
    int n = MIN(x->len - x->done, EP0_MPS);
    if (!wait_clear(&EP0_CS, EP0_CS_IN_BUSY))
        dev_log("usb: EP0 IN still busy");
    for (int i = 0; i < n; i++)
        REG8(EP0_IN_BUF + i) = x->buf[x->done + i];
    x->last = n;
    x->final = x->done + n == x->len && !(n == EP0_MPS && x->zlp);
    EP0_INCNT = n;
    if (x->final)
        EP0_CS |= EP0_CS_STATUS;
}

static void ep0_in_done(void)
{
    struct xfer *x = &xfers[EP_CONTROL][DIR_IN];
    IN_PEND = 1;
    if (!x->active)
        return;
    x->done += x->last;
    if (!x->final) {
        ep0_in_load(x);
        return;
    }
    complete(EP_CONTROL, DIR_IN, 0, x->done);
    /* the controller has answered the status stage itself */
    struct xfer *s = &xfers[EP_CONTROL][DIR_OUT];
    if (s->active && s->len == 0)
        complete(EP_CONTROL, DIR_OUT, 0, 0);
}

static void ep0_out_read(struct xfer *x)
{
    if (EP0_CS & EP0_CS_OUT_BUSY)
        return;
    ep0_out_held = false;
    int count = EP0_OUTCNT;
    int n = MIN(count, x->len - x->done);
    for (int i = 0; i < n; i++)
        x->buf[x->done + i] = REG8(EP0_OUT_BUF + i);
    x->done += n;
    if (x->done == x->len || count < EP0_MPS)
        complete(EP_CONTROL, DIR_OUT, 0, x->done);
    else
        EP0_OUTCNT = 0;
}

static void ep0_out_done(void)
{
    struct xfer *x = &xfers[EP_CONTROL][DIR_OUT];
    OUT_PEND = 1;
    if (EP0_OUTCNT == 0)
        return;                 /* a status stage, handled by the controller */
    if (x->active && x->len > 0)
        ep0_out_read(x);
    else
        ep0_out_held = true;
}

static void setup_received(void)
{
    uint8_t raw[8];
    USB_PEND = USB_IRQ_SETUP;
    for (int i = 0; i < 8; i++)
        raw[i] = REG8(SETUP_BUF + i);
    /* a new request ends whatever EP0 was doing, a stall included */
    if (EP0_CS & EP0_CS_STALL)
        EP0_CS &= ~EP0_CS_STALL;
    IN_PEND = 1;
    OUT_PEND = 1;
    cancel_ep0();
    EP0_OUTCNT = 0;
    usb_core_control_cancelled();

    struct usb_ctrlrequest req = {
        .bRequestType = raw[0],
        .bRequest = raw[1],
        .wValue = raw[2] | raw[3] << 8,
        .wIndex = raw[4] | raw[5] << 8,
        .wLength = raw[6] | raw[7] << 8,
    };
    ep0_wlength = req.wLength;
    if (usb_drv_is_set_address(&req))
        usb_core_notify_set_address(req.wValue & 0x7f);
    else
        usb_core_setup_received(&req);
}

static int ep0_send(void *ptr, int length)
{
    if (length == 0 && !xfers[EP_CONTROL][DIR_OUT].active) {
        /* the status stage of a request without IN data */
        EP0_CS |= EP0_CS_STATUS;
        complete(EP_CONTROL, DIR_IN, 0, 0);
        return 0;
    }
    struct xfer *x = &xfers[EP_CONTROL][DIR_IN];
    x->buf = ptr;
    x->len = length;
    x->done = 0;
    x->zlp = length % EP0_MPS == 0 && length < ep0_wlength;
    x->active = true;
    ep0_in_load(x);
    return 0;
}

static int ep0_recv(void *ptr, int length)
{
    struct xfer *x = &xfers[EP_CONTROL][DIR_OUT];
    x->buf = ptr;
    x->len = length;
    x->done = 0;
    x->active = true;
    if (length == 0) {
        if (ep0_wlength == 0) {
            /* no data stage: the status stage follows at once */
            EP0_CS |= EP0_CS_STATUS;
            complete(EP_CONTROL, DIR_OUT, 0, 0);
        }
        /* else completed with the IN data */
    } else if (ep0_out_held) {
        ep0_out_read(x);
    }
    return 0;
}

/* Endpoints 1..4 */

static void in_load(int n, struct xfer *x)
{
    int k = MIN(x->len - x->done, x->mps);
    if (!wait_clear(&INCS(n), CS_BUSY))
        dev_log("usb: EP%d IN still busy", n);
    fifo_write(n, x->buf + x->done, k);
    x->last = k;
    INCNT(n) = k;
    INCS(n) |= CS_BUSY;
}

static void in_done(int n)
{
    struct xfer *x = &xfers[n][DIR_IN];
    IN_PEND = 1u << n;
    if (!x->active)
        return;
    x->done += x->last;
    if (x->done < x->len)
        in_load(n, x);
    else
        complete(n, DIR_IN, 0, x->done);
}

static void out_done(int n)
{
    struct xfer *x = &xfers[n][DIR_OUT];
    OUT_PEND = 1u << n;
    if (!x->active || (OUTCS(n) & CS_BUSY))
        return;
    int count = OUTCNT(n);
    int left = x->len - x->done;
    int k = MIN(count, left);
    fifo_read(n, x->buf + x->done, k, count);
    x->done += k;
    if (x->done == x->len || count < x->mps)
        complete(n, DIR_OUT, count > left ? -1 : 0, x->done);
    else
        OUTCS(n) |= CS_BUSY;
}

static int transfer(int ep, void *ptr, int length, bool in, bool blocking)
{
    int n = EP_NUM(ep), dir = in ? DIR_IN : DIR_OUT;
    struct xfer *x = &xfers[n][dir];
    int ret = 0;

    int old = disable_irq_save();
    if (!running) {
        restore_irq(old);
        return -1;
    }
    x->blocking = blocking;
    if (n == EP_CONTROL) {
        ret = in ? ep0_send(ptr, length) : ep0_recv(ptr, length);
    } else {
        x->buf = ptr;
        x->len = length;
        x->done = 0;
        x->status = 0;
        x->active = true;
        if (in)
            in_load(n, x);
        else if (!(OUTCS(n) & CS_BUSY))
            OUTCS(n) |= CS_BUSY;
    }
    restore_irq(old);

    if (blocking) {
        semaphore_wait(&x->sem, TIMEOUT_BLOCK);
        ret = x->status;
    }
    return ret;
}

int usb_drv_send(int endpoint, void *ptr, int length)
{
    return transfer(endpoint, ptr, length, true, true);
}

int usb_drv_send_nonblocking(int endpoint, void *ptr, int length)
{
    return transfer(endpoint, ptr, length, true, false);
}

int usb_drv_recv_blocking(int endpoint, void *ptr, int length)
{
    return transfer(endpoint, ptr, length, false, true);
}

int usb_drv_recv_nonblocking(int endpoint, void *ptr, int length)
{
    return transfer(endpoint, ptr, length, false, false);
}

/* Interrupts */

static void bus_reset(void)
{
    USB_PEND = USB_IRQ_RESET;
    high_speed = false;
    usb_drv_cancel_all_transfers();
    usb_core_bus_reset();
}

static void otg_event(void)
{
    OTG_PEND = OTG_PEND & OTG_IE;
    if (OTG_STATE == OTG_PERIPHERAL)
        USB_IE |= USB_IRQ_HS | USB_IRQ_RESET | USB_IRQ_SETUP;
}

void usb_drv_int(void)
{
    uint8_t v = VECTOR;

    if (v != V_RESUME) {
        for (int i = 0; i < 8 && (LOWPOWER & LOWPOWER_WAKE); i++)
            LOWPOWER = (LOWPOWER & LOWPOWER_KEEP) | LOWPOWER_WAKE;
    }

    int step = (v - V_IN(0)) % 0xc;
    if (v >= V_IN(0) && v <= V_OUT(USB_NUM_ENDPOINTS - 1) &&
        (step == 0 || step == V_OUT(0) - V_IN(0))) {
        int n = (v - V_IN(0)) / 0xc;
        bool out = step != 0;
        if (n == EP_CONTROL)
            out ? ep0_out_done() : ep0_in_done();
        else
            out ? out_done(n) : in_done(n);
        return;
    }

    switch (v) {
    case V_SETUP:
        setup_received();
        break;
    case V_RESET:
        bus_reset();
        break;
    case V_HS:
        USB_PEND = USB_IRQ_HS;
        high_speed = true;
        break;
    case V_SOF:
        USB_PEND = USB_IRQ_SOF;
        USB_IE &= ~USB_IRQ_SOF;
        break;
    case V_SUSPEND:             /* not enabled; Rockbox stays powered */
        USB_PEND = USB_IRQ_SUSPEND;
        break;
    case V_OTG:
        otg_event();
        break;
    case V_IN_NAK:
        IN_NAK_PEND = IN_NAK_PEND;
        break;
    case V_OUT_NAK:
        OUT_NAK_PEND = OUT_NAK_PEND;
        break;
    case V_RESUME: {
        uint8_t lp = LOWPOWER;
        LOWPOWER = (lp & LOWPOWER_KEEP) | LOWPOWER_RESUMED;
        LOWPOWER = lp & LOWPOWER_KEEP & ~LOWPOWER_BIT1;
        break;
    }
    case V_EC:
        V_EC_PEND = V_EC_PEND;
        break;
    case V_F0:
        V_F0_PEND = EPS_BULK;
        V_F0_IE = 0;
        break;
    default:
        /* a source this driver cannot clear: stop, rather than spin here */
        nvic_disable_irq(LARK_IRQ_USB);
        dev_log("usb: unknown interrupt vector %02x, USB interrupt off", v);
        break;
    }
}

void usb_irq_handler(void)
{
    usb_drv_int();
}

void usb_drv_int_enable(bool enable)
{
    if (enable)
        nvic_enable_irq(LARK_IRQ_USB);
    else
        nvic_disable_irq(LARK_IRQ_USB);
}

/* Bring-up */

void usb_drv_startup(void)
{
    /* Each endpoint direction has its own type field (INCON/OUTCON): any
     * type on any endpoint but EP0. USB serial needs an interrupt IN one
     * (Linux's cdc_acm refuses a control interface without it). */
    for (int n = 0; n < USB_NUM_ENDPOINTS; n++) {
        int type = n == 0 ? USB_ENDPOINT_XFER_CONTROL : USB_ENDPOINT_TYPE_ANY;
        usb_drv_ep_specs[n].type[DIR_IN] = type;
        usb_drv_ep_specs[n].type[DIR_OUT] = type;
        semaphore_init(&xfers[n][DIR_IN].sem, 1, 0);
        semaphore_init(&xfers[n][DIR_OUT].sem, 1, 0);
    }
    /* Power the PHY down: this ends a session the boot ROM left with the
     * host, so it sees us leave. */
    lark_module_clock(LARK_MODULE_USB, true);
    controller_off();
}

void usb_drv_init(void)
{
    if (running)
        return;
    for (int n = 0; n < USB_NUM_ENDPOINTS; n++) {
        cancel(n, DIR_IN);
        cancel(n, DIR_OUT);
    }
    ep0_out_held = false;
    high_speed = false;

    LARK_MEMCLKSRC1 |= LARK_MEMCLKSRC1_USB;
    lark_module_clock(LARK_MODULE_USB, true);
    controller_reset();
    CONNECT |= CONNECT_OFF;
    PHY_CTL0 = 0x0c;
    PHY_CTL1 = 0x10;
    for (unsigned i = 0; i < ARRAYLEN(phy_setup); i++) {
        phy_write(phy_setup[i].reg, phy_setup[i].val);
        if (i == 0)
            udelay(10);
    }

    OUT_MAXPKT(0) = EP0_MPS;
    IN_MAXPKT(0) = EP0_MPS;
    ep_reset(0, false, EP_RESET_FIFO | EP_RESET_TOGGLE);
    OUT_IE |= 1;
    EP0_OUTCNT = 0;
    ep_reset(0, true, EP_RESET_FIFO | EP_RESET_TOGGLE);
    IN_IE |= 1;

    OTG_IE |= OTG_IRQ_STATE;
    LOWPOWER |= LOWPOWER_SETUP;
    running = true;
    usb_drv_int_enable(true);
    usb_attach();   /* USB_DETECT_BY_REQUEST: the host's requests decide */
}

void usb_attach(void)
{
    if (running)
        CONNECT &= ~CONNECT_OFF;
}

void usb_drv_exit(void)
{
    if (!running)
        return;
    usb_drv_int_enable(false);
    CONNECT |= CONNECT_OFF;
    running = false;
    usb_drv_cancel_all_transfers();
    controller_off();
    LARK_MEMCLKSRC1 &= ~LARK_MEMCLKSRC1_USB;
}

/* Endpoints */

void usb_drv_ep_init(const struct usb_drv_ep_alloc_ctx *ctx, int endpoint)
{
    int n = EP_NUM(endpoint), dir = EP_DIR(endpoint);
    bool in = dir == DIR_IN;
    if (n == EP_CONTROL || n >= USB_NUM_ENDPOINTS)
        return;
    int type = ctx->type[n][dir];
    int mps = type == USB_ENDPOINT_XFER_BULK ? (high_speed ? 512 : 64) :
              MIN(ctx->max_packet_size[n][dir] > 0 ?
                  ctx->max_packet_size[n][dir] : 64, high_speed ? 512 : 64);
    xfers[n][dir].mps = mps;

    int old = disable_irq_save();
    if (in) {
        IN_START(n) = in_start[n];
        IN_MAXPKT(n) = mps;
        INCON(n) = CON_TYPE(type);
        EP_CONFIG = n | EP_IN;
    } else {
        OUT_START(n) = out_start[n];
        OUT_MAXPKT(n) = mps;
        OUTCON(n) = CON_TYPE(type);
        EP_CONFIG = n;
    }
    ep_reset(n, in, EP_RESET_FIFO | EP_RESET_TOGGLE);
    if (in) {
        IN_IE |= 1u << n;
        INCON(n) |= CON_VALID;
    } else {
        OUT_IE |= 1u << n;
        OUTCON(n) |= CON_VALID;
    }
    restore_irq(old);
}

void usb_drv_ep_deinit(const struct usb_drv_ep_alloc_ctx *ctx, int endpoint)
{
    (void)ctx;
    int n = EP_NUM(endpoint);
    bool in = EP_DIR(endpoint) == DIR_IN;
    if (n == EP_CONTROL || n >= USB_NUM_ENDPOINTS)
        return;
    int old = disable_irq_save();
    if (in) {
        INCON(n) &= ~CON_VALID;
        IN_IE &= ~(1u << n);
    } else {
        OUTCON(n) &= ~CON_VALID;
        OUT_IE &= ~(1u << n);
    }
    cancel(n, in ? DIR_IN : DIR_OUT);
    restore_irq(old);
}

void usb_drv_cancel_all_transfers(void)
{
    int old = disable_irq_save();
    cancel_ep0();
    for (int n = 1; n < USB_NUM_ENDPOINTS; n++) {
        cancel(n, DIR_IN);
        cancel(n, DIR_OUT);
        if (running) {
            ep_reset(n, true, EP_RESET_FIFO);
            ep_reset(n, false, EP_RESET_FIFO);
        }
    }
    if (running) {
        IN_PEND = EPS_BULK;
        OUT_PEND = EPS_BULK;
    }
    restore_irq(old);
}

void usb_drv_reset_endpoint(int endpoint, bool send)
{
    int n = EP_NUM(endpoint);
    int old = disable_irq_save();
    if (n == EP_CONTROL) {
        cancel_ep0();
    } else if (n < USB_NUM_ENDPOINTS) {
        cancel(n, send ? DIR_IN : DIR_OUT);
        ep_reset(n, send, EP_RESET_FIFO | EP_RESET_TOGGLE);
    }
    restore_irq(old);
}

void usb_drv_stall(int endpoint, bool stall, bool in)
{
    int n = EP_NUM(endpoint);
    int old = disable_irq_save();
    if (n == EP_CONTROL) {
        /* until the next SETUP */
        if (stall) {
            cancel_ep0();
            EP0_CS |= EP0_CS_STALL;
        } else {
            EP0_CS &= ~EP0_CS_STALL;
        }
    } else if (n < USB_NUM_ENDPOINTS) {
        volatile uint8_t *con = in ? &INCON(n) : &OUTCON(n);
        if (stall) {
            *con |= CON_STALL;
            if (!in)
                OUT_PEND = 1u << n;
            ep_reset(n, in, EP_RESET_TOGGLE);
        } else {
            *con &= ~CON_STALL;
        }
    }
    restore_irq(old);
}

bool usb_drv_stalled(int endpoint, bool in)
{
    int n = EP_NUM(endpoint);
    if (n == EP_CONTROL)
        return EP0_CS & EP0_CS_STALL;
    return (in ? INCON(n) : OUTCON(n)) & CON_STALL;
}

bool usb_drv_powered(void)
{
    return LARK_PMU_DET & LARK_PMU_DET_DC5V;
}

bool usb_drv_connected(void)
{
    return running && !(CONNECT & CONNECT_OFF);
}

int usb_drv_port_speed(void)
{
    return high_speed ? 1 : 0;
}

void usb_drv_set_test_mode(int mode)
{
    (void)mode;
}
