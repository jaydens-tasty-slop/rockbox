/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Bluetooth (bt_drv.h): the Lark's own controller, a CPU with a ROM.
 * Register facts: lark.h.
 *
 * NOT FROM A DATASHEET: the registers, the bring-up, the trims and the
 * rings' layout were found in the TS17's bring-up (analysis of the stock
 * firmware, and measurement); none is decoded beyond what is named here.
 *
 * Bring-up: the controller's RAM (RAM5) gets a parameter table, edited
 * with this unit's eFuse trims, at its start and a patch for the ROM at
 * PATCH_ADDR; both are files of the stock firmware (stockfs-lark.c). Then
 * its power, clocks and reset are released and it reports ready on a
 * message ring. HCI_Reset and everything after it is the stack's.
 *
 * Transport: rings in SRAM shared with the controller (RAM2). A ring has a
 * header of eight u16s (struct ring) and its data; the reader owns head,
 * the writer tail. A message ring frames each message as a u32 length and
 * the message padded to 4, with a 0 length meaning "continued at the
 * start"; an HCI ring is a byte stream. The controller finds the message
 * rings' headers through offsets at SHM_MSG_TX_ID and SHM_MSG_RX_ID; a
 * message tells it where the HCI rings are. Each HCI packet is a header
 * {u16 packet length rounded up to 4, u8 H4 type, 0} and the packet
 * without its H4 byte, padded to 4. A doorbell tells the controller there
 * is work; it interrupts us on LARK_IRQ_BT.
 */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include <string.h>
#include "nvic-arm.h"
#include "bt_drv.h"
#include "devlog.h"
#include "stockfs-lark.h"

#define TABLE_FILE  "bttbl_b.bin"
#define PATCH_FILE  "bt_pth_b.bin"
#define TABLE_ADDR  LARK_RAM5_BASE
#define TABLE_ROOM  0x1310          /* the patch follows the table */
#define PATCH_ADDR  (TABLE_ADDR + TABLE_ROOM)
#define READY_TIMEOUT HZ            /* it takes 0.27 s */

#define RESET_BT    BIT_N(LARK_MODULE_BT - 32)  /* in LARK_RESET1 */

struct ring {
    uint16_t head, tmp_head;        /* the reader's */
    uint16_t tail, tmp_tail;        /* the writer's */
    uint16_t data;                  /* offset from SHM */
    uint16_t size;
    uint16_t hlen;                  /* 4: a message ring, 0: a stream */
    uint16_t next;                  /* unused */
};

/* Shared memory: the message rings where stock has them, then HCI rings
 * big enough for all of the controller's ACL buffers (6 of 1021 bytes) */
#define SHM             LARK_RAM2_BASE
#define SHM_MSG_TX_ID   0x04        /* u16: our message ring's header */
#define SHM_MSG_RX_ID   0x10        /* u16: the controller's */
#define MSG_TX          0x34
#define MSG_RX          0x144
#define MSG_SIZE        0x100
#define HCI_RX          0x25c
#define HCI_SIZE        0x2000
#define HCI_TX          (HCI_RX + sizeof(struct ring) + HCI_SIZE)
#define SHM_END         (HCI_TX + sizeof(struct ring) + HCI_SIZE)
#define RING(id)        ((volatile struct ring *)(SHM + (id)))

/* Messages: a u16 id, then u32 parameters at +4, +8, +0xc */
#define MSG_LEN         0x14
#define MSG_BD_ADDR     0x401       /* address bits 31:0, 47:32 */
#define MSG_HCI_RINGS   0x402       /* its RX ring, its TX ring, log ring */
#define MSG_READY       0x403       /* from the controller */

/* Received HCI packets, H4 type first; larger ones are dropped (the stack
 * takes at most 1024 bytes anyway) */
#define RX_MAX          (1 + 4 + 1024)

static bt_drv_recv_fn recv;
static volatile bool ready;
static bool running;
static uint8_t rx_pkt[(RX_MAX + 3) & ~3] __attribute__((aligned(4)));
static unsigned int rx_dropped;

static uint32_t ring_used(uint32_t head, uint32_t tail, uint32_t size)
{
    return tail >= head ? tail - head : size - head + tail;
}

static void ring_get(volatile struct ring *r, uint32_t pos, void *dst,
                     uint32_t n)
{
    const uint8_t *d = (const uint8_t *)SHM + r->data;
    uint32_t k = MIN(n, r->size - pos);
    memcpy(dst, d + pos, k);
    memcpy((uint8_t *)dst + k, d, n - k);
}

static uint32_t ring_put(volatile struct ring *r, uint32_t pos,
                         const void *src, uint32_t n)
{
    uint8_t *d = (uint8_t *)SHM + r->data;
    uint32_t size = r->size, k = MIN(n, size - pos);
    memcpy(d + pos, src, k);
    memcpy(d, (const uint8_t *)src + k, n - k);
    return (pos + n) % size;
}

static void ring_init(uint32_t id, uint32_t size, uint32_t hlen)
{
    volatile struct ring *r = RING(id);
    r->head = r->tmp_head = r->tail = r->tmp_tail = 0;
    r->data = id + sizeof(struct ring);
    r->size = size;
    r->hlen = hlen;
    r->next = 0;
}

static void ring_set_tail(volatile struct ring *r, uint32_t tail)
{
    __asm__ volatile("dmb" ::: "memory");
    r->tmp_tail = tail;
    r->tail = tail;
}

static void ring_set_head(volatile struct ring *r, uint32_t head)
{
    r->tmp_head = head;
    r->head = head;
}

static void doorbell(void)
{
    __asm__ volatile("dsb" ::: "memory");
    LARK_BT_DOORBELL = 0;
    udelay(1);
    LARK_BT_DOORBELL = 1;
}

/* Only before the controller starts, into an empty ring */
static void msg_put(uint16_t id, uint32_t a, uint32_t b, uint32_t c)
{
    const uint32_t m[1 + MSG_LEN / 4] = { MSG_LEN, id, a, b, c, 0 };
    volatile struct ring *r = RING(MSG_TX);
    ring_set_tail(r, ring_put(r, r->tail, m, sizeof m));
}

static void msg_poll(void)
{
    volatile struct ring *r = RING(MSG_RX);
    uint32_t size = r->size;
    while (r->head != r->tail) {
        uint32_t head = r->head, len = 0;
        if (head + 4 <= size)
            ring_get(r, head, &len, 4);
        if (!len) {                 /* continued at the start */
            ring_set_head(r, 0);
            continue;
        }
        uint32_t step = 4 + ((len + 3) & ~3u);
        if (step > ring_used(head, r->tail, size)) {
            ring_set_head(r, r->tail);      /* malformed: drop it all */
            break;
        }
        uint16_t id;
        ring_get(r, (head + 4) % size, &id, 2);
        if (id == MSG_READY)
            ready = true;
        else
            dev_log("bt: message %x from the controller", id);
        ring_set_head(r, (head + step) % size);
    }
}

/* An HCI packet's length from its own header, 0 if it does not fit in
 * AVAIL bytes */
static uint32_t hci_len(uint8_t type, const uint8_t *p, uint32_t avail)
{
    uint32_t len = 0;
    if (type == BT_H4_EVT && avail >= 2)
        len = 2 + p[1];
    else if (type == BT_H4_ACL && avail >= 4)
        len = 4 + (p[2] | p[3] << 8);
    else if (type == BT_H4_SCO && avail >= 3)
        len = 3 + p[2];
    return len <= avail ? len : 0;
}

static void hci_poll(void)
{
    volatile struct ring *r = RING(HCI_RX);
    uint32_t size = r->size;
    for (;;) {
        uint32_t head = r->head, used = ring_used(head, r->tail, size);
        uint8_t h[4];
        if (used < sizeof h)
            break;
        ring_get(r, head, h, sizeof h);
        uint32_t alen = h[0] | h[1] << 8;
        if (sizeof h + alen > used) {
            if (sizeof h + alen >= size)    /* malformed */
                ring_set_head(r, r->tail);
            break;                  /* or the rest is still coming */
        }
        uint32_t len = 0;
        if (1 + alen <= sizeof rx_pkt) {
            ring_get(r, (head + sizeof h) % size, rx_pkt + 1, alen);
            len = hci_len(h[2], rx_pkt + 1, alen);
        }
        ring_set_head(r, (head + sizeof h + alen) % size);
        if (len) {
            rx_pkt[0] = h[2];
            recv(rx_pkt, 1 + len);
        } else {
            rx_dropped++;
        }
    }
}

void bt_irq_handler(void)
{
    LARK_BT_IRQ_CLEAR = 1;
    msg_poll();
    hci_poll();
}

bool bt_drv_send(const void *pkt, size_t len)
{
    const uint8_t *p = pkt;
    if (!running || len < 2)
        return false;

    volatile struct ring *r = RING(HCI_TX);
    uint32_t size = r->size, tail = r->tail;
    uint32_t body = len - 1, alen = (body + 3) & ~3u;
    if (size - 1 - ring_used(r->head, tail, size) < 4 + alen)
        return false;

    static const uint8_t pad[3];
    const uint8_t h[4] = { alen, alen >> 8, p[0], 0 };
    tail = ring_put(r, tail, h, sizeof h);
    tail = ring_put(r, tail, p + 1, body);
    tail = ring_put(r, tail, pad, alen - body);
    ring_set_tail(r, tail);
    doorbell();
    return true;
}

/* The unit's address, stock's setting BT_MAC (12 hex digits). Without it
 * the controller keeps its table's default. */
static bool read_address(uint32_t *lo, uint32_t *hi)
{
    char s[12];
    uint64_t a = 0;
    if (lark_stock_setting("BT_MAC", s, sizeof s) != sizeof s)
        return false;
    for (size_t i = 0; i < sizeof s; i++) {
        char c = s[i] | 0x20;
        int v = c >= '0' && c <= '9' ? c - '0' :
                c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0)
            return false;
        a = a << 4 | v;
    }
    *lo = a;
    *hi = a >> 32;
    return a && a != 0xffffffffffffull;
}

static void shm_init(void)
{
    static int have_address = -1;
    static uint32_t addr_lo, addr_hi;
    if (have_address < 0)
        have_address = read_address(&addr_lo, &addr_hi);

    memset((void *)SHM, 0, SHM_END);
    *(volatile uint16_t *)(SHM + SHM_MSG_TX_ID) = MSG_TX;
    *(volatile uint16_t *)(SHM + SHM_MSG_RX_ID) = MSG_RX;
    ring_init(MSG_TX, MSG_SIZE, 4);
    ring_init(MSG_RX, MSG_SIZE, 4);
    ring_init(HCI_RX, HCI_SIZE, 0);
    ring_init(HCI_TX, HCI_SIZE, 0);
    if (have_address)
        msg_put(MSG_BD_ADDR, addr_lo, addr_hi, 0);
    msg_put(MSG_HCI_RINGS, HCI_RX, HCI_TX, 0);
}

/* Word writes only into the controller's RAM */
static void load(uint32_t dst, const void *src, uint32_t size)
{
    const uint32_t *s = src;
    volatile uint32_t *d = (volatile uint32_t *)dst;
    uint32_t i;
    for (i = 0; i < size / 4; i++)
        d[i] = s[i];
    if (size % 4) {
        uint32_t w = 0;
        memcpy(&w, (const uint8_t *)src + 4 * i, size % 4);
        d[i] = w;
    }
}

static void table_byte(uint32_t offset, uint8_t clear, uint8_t set)
{
    volatile uint32_t *w = (volatile uint32_t *)(TABLE_ADDR + (offset & ~3u));
    unsigned int shift = (offset & 3) * 8;
    *w = (*w & ~((uint32_t)clear << shift)) | (uint32_t)set << shift;
}

static void table_word(uint32_t offset, uint32_t v)
{
    *(volatile uint32_t *)(TABLE_ADDR + offset) = v;
}

/* The unit's trims: eFuse fields (bit offset, width), the controller
 * table's words that take them, and the table's fixed choices (byte
 * offset, bits cleared, bits set). Firmware analysis; the choices' bits
 * are not decoded beyond the log UART's. */
enum { TRIM_AVDD, TRIM_POWER_LO, TRIM_POWER_HI, TRIM_RF, TRIM_HOSC, TRIM_HOSC2 };
static const struct { uint16_t offset; uint8_t bits; } efuse_trims[] =
{
    [TRIM_AVDD]     = { 0xd6, 4 },
    [TRIM_POWER_LO] = { 0xde, 2 },
    [TRIM_POWER_HI] = { 0xe0, 2 },
    [TRIM_RF]       = { 0xe4, 28 },
    [TRIM_HOSC]     = { 0x100, 8 },     /* the crystal's load capacitance */
    [TRIM_HOSC2]    = { 0x108, 8 },     /* overrides TRIM_HOSC */
};
#define TABLE_AVDD      0x50
#define TABLE_POWER     0x54
#define TABLE_RF        0x58
#define TABLE_RF_FLAGS  0x43            /* with both RF and AVDD trims ... */
#define TABLE_RF_AVDD   0x10            /* ... this bit is set */
static const struct { uint8_t offset, clear, set; } table_choices[] =
{
    { 0x42, 0xa3, 0 }, { 0x43, 0, 0x20 }, { 0x44, 0x04, 0x30 },
};

static uint32_t efuse_trim(int which)
{
    return lark_efuse_bits(efuse_trims[which].offset, efuse_trims[which].bits);
}

/* The unit's RF trims (an unset field leaves the table's value), and the
 * fixed choices: among them the controller's log UART off (its pins are
 * our console's) */
static void table_edit(void)
{
    uint32_t avdd = efuse_trim(TRIM_AVDD);
    uint32_t power = efuse_trim(TRIM_POWER_LO) |
                     efuse_trim(TRIM_POWER_HI) << efuse_trims[TRIM_POWER_LO].bits;
    uint32_t rf = efuse_trim(TRIM_RF);
    if (avdd)
        table_word(TABLE_AVDD, avdd);
    if (power)
        table_word(TABLE_POWER, power);
    if (rf) {
        table_word(TABLE_RF, rf);
        if (avdd)
            table_byte(TABLE_RF_FLAGS, 0, TABLE_RF_AVDD);
    }
    for (unsigned i = 0; i < ARRAYLEN(table_choices); i++)
        table_byte(table_choices[i].offset, table_choices[i].clear,
                   table_choices[i].set);
}

/* The crystal's load capacitance, trimmed per unit in the eFuse (a second
 * field overrides the first), set for the controller (from stock firmware);
 * left as it is on a unit without a trim */
static void hosc_trim(void)
{
    uint32_t cap = efuse_trim(TRIM_HOSC);
    if (!cap)
        return;
    cap = efuse_trim(TRIM_HOSC2) ?: cap;
    LARK_HOSCLDO_CTL = LARK_HOSCLDO_TRIM;
    LARK_HOSC_CTL = (LARK_HOSC_CTL & LARK_HOSC_CAP_MASK) | LARK_HOSC_TRIM;
    LARK_HOSCLDO_CTL = (LARK_HOSCLDO_CTL & ~LARK_HOSCLDO_HIGH) | LARK_HOSCLDO_CAP(cap);
    udelay(10);
    LARK_HOSCLDO_CTL |= LARK_HOSCLDO_BIT24;
    LARK_HOSC_CTL = (LARK_HOSC_CTL & ~LARK_HOSC_CAP_MASK) | LARK_HOSC_CAP(cap);
}

bool bt_drv_open(bt_drv_recv_fn fn)
{
    uint32_t table_size, patch_size;
    const void *table = lark_stock_file(TABLE_FILE, &table_size);
    const void *patch = lark_stock_file(PATCH_FILE, &patch_size);
    if (!table || !patch || table_size > PATCH_ADDR - TABLE_ADDR ||
        patch_size > LARK_RAM5_BASE + LARK_RAM5_SIZE - PATCH_ADDR ||
        ((uintptr_t)table | (uintptr_t)patch) & 3) {
        dev_log("bt: no controller patch in NOR");
        return false;
    }

    recv = fn;
    ready = false;
    LARK_RESET1 &= ~RESET_BT;
    LARK_PWRGATE = (LARK_PWRGATE & ~LARK_PWRGATE_BT_MASK) | LARK_PWRGATE_BT_ON;
    shm_init();

    LARK_MEMCLKSRC1 &= ~LARK_MEMCLK_BT;     /* its RAM is ours to load */
    load(TABLE_ADDR, table, table_size);
    table_edit();
    load(PATCH_ADDR, patch, patch_size);

    hosc_trim();
    LARK_LOSC_CTL |= LARK_LOSC_ON;
    LARK_MEMCLKSRC1 |= LARK_MEMCLK_BT;
    LARK_MEMCLKEN1 |= LARK_MEMCLK_BT;
    LARK_CLKEN1 |= LARK_CLKEN1_BT;
    LARK_CLK_BT0 |= LARK_CLK_BT_ON;
    LARK_CLK_BT1 |= LARK_CLK_BT_ON;
    LARK_BT_IRQ_CLEAR = 1;
    nvic_clear_pending_irq(LARK_IRQ_BT);
    nvic_enable_irq(LARK_IRQ_BT);
    LARK_RESET1 |= RESET_BT;                /* it runs */

    long end = current_tick + READY_TIMEOUT;
    while (!ready && TIME_BEFORE(current_tick, end))
        sleep(1);
    if (!ready) {
        dev_log("bt: the controller did not start");
        bt_drv_close();
        return false;
    }
    running = true;
    return true;
}

void bt_drv_close(void)
{
    running = false;
    nvic_disable_irq(LARK_IRQ_BT);
    LARK_RESET1 &= ~RESET_BT;
    LARK_CLKEN1 &= ~LARK_CLKEN1_BT;
    LARK_PWRGATE = (LARK_PWRGATE & ~LARK_PWRGATE_BT_MASK) | LARK_PWRGATE_BT_OFF;
    if (rx_dropped)
        dev_log("bt: %u received packets dropped", rx_dropped);
    rx_dropped = 0;
    recv = NULL;
}
