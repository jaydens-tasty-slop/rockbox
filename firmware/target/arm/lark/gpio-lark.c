/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "config.h"
#include "system.h"
#include "panic.h"
#include "nvic-arm.h"
#include "gpio-lark.h"
#ifdef HAVE_DEVLOG
#include "devlog.h"
#endif

void lark_module_start(int id)
{
    volatile unsigned long *reset = id < 32 ? &LARK_RESET0 : &LARK_RESET1;
    volatile unsigned long *clken = id < 32 ? &LARK_CLKEN0 : &LARK_CLKEN1;
    const uint32_t bit = 1u << (id % 32);

    int old = disable_irq_save();
    *reset &= ~bit;
    *clken |= bit;
    restore_irq(old);
    udelay(1);
    old = disable_irq_save();
    *reset |= bit;
    restore_irq(old);
}

void lark_module_reset(int id)
{
    volatile unsigned long *reset = id < 32 ? &LARK_RESET0 : &LARK_RESET1;
    const uint32_t bit = 1u << (id % 32);

    int old = disable_irq_save();
    *reset &= ~bit;
    restore_irq(old);
    udelay(1);
    old = disable_irq_save();
    *reset |= bit;
    restore_irq(old);
}

void lark_module_clock(int id, bool on)
{
    volatile unsigned long *clken = id < 32 ? &LARK_CLKEN0 : &LARK_CLKEN1;
    const uint32_t bit = 1u << (id % 32);

    int old = disable_irq_save();
    if (on)
        *clken |= bit;
    else
        *clken &= ~bit;
    restore_irq(old);
}

/* Each pad's owner, from the board's list; a pin listed twice fails the
 * build (Rockbox turns -Woverride-init off) */
#define PAD_OWNER(name, pin, owner) [pin] = LARK_PAD_##owner,
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Woverride-init"
static const uint8_t pad_owner[LARK_GPIO_PORTS * 32] = {
    LARK_BOARD_PADS(PAD_OWNER)
};
#pragma GCC diagnostic pop

static bool pad_allowed(enum lark_pad_owner owner, int pin)
{
    if (pin < 0 || pin >= (int)ARRAYLEN(pad_owner))
        panicf("pad: no GPIO%d", pin);
    if (owner == pad_owner[pin] && owner != LARK_PAD_NONE)
        return true;
#ifdef HAVE_DEVLOG
    dev_log("pad GPIO%d %s: owner %d, asked by %d", pin,
            owner == LARK_PAD_DEV ? "taken by a dev probe" : "REFUSED",
            pad_owner[pin], owner);
#endif
    return owner == LARK_PAD_DEV;
}

void lark_pin_mode(enum lark_pad_owner owner, int pin, uint32_t mode)
{
    if (!pad_allowed(owner, pin))
        return;
    const uint32_t mask = LARK_PIN_PAD_MASK | LARK_PIN_FUNC_MASK;
    LARK_PIN_CTL(pin) = (LARK_PIN_CTL(pin) & ~mask) | (mode & mask);
}

uint32_t lark_pin_ctl(int pin)
{
    return LARK_PIN_CTL(pin);
}

void lark_pin_restore(enum lark_pad_owner owner, int pin, uint32_t ctl)
{
    if (pad_allowed(owner, pin))
        LARK_PIN_CTL(pin) = ctl;
}

static void gpio_level(int pin, bool high)
{
    if (high)
        LARK_GPIO_SET(pin / 32) = 1u << (pin % 32);
    else
        LARK_GPIO_CLR(pin / 32) = 1u << (pin % 32);
}

void lark_gpio_set(enum lark_pad_owner owner, int pin, bool high)
{
    if (pad_allowed(owner, pin))
        gpio_level(pin, high);
}

bool lark_gpio_get(int pin)
{
    return LARK_GPIO_IN(pin / 32) & (1u << (pin % 32));
}

/* The level is set first, so the pin never glitches the other way */
void lark_gpio_output(enum lark_pad_owner owner, int pin, bool high)
{
    if (!pad_allowed(owner, pin))
        return;
    gpio_level(pin, high);
    LARK_PIN_CTL(pin) = (LARK_PIN_CTL(pin) &
                         ~(LARK_PIN_FUNC_MASK | LARK_PIN_IN_EN)) | LARK_PIN_OUT_EN;
}

void lark_gpio_input(enum lark_pad_owner owner, int pin)
{
    if (!pad_allowed(owner, pin))
        return;
    LARK_PIN_CTL(pin) = (LARK_PIN_CTL(pin) &
                         ~(LARK_PIN_FUNC_MASK | LARK_PIN_OUT_EN)) | LARK_PIN_IN_EN;
}

void lark_gpio_latch(enum lark_pad_owner owner, int pin, uint32_t trigger)
{
    if (!pad_allowed(owner, pin))
        return;
    int old = disable_irq_save();
    LARK_PIN_CTL(pin) = (LARK_PIN_CTL(pin) & ~LARK_PIN_EDGE_MASK) |
                        LARK_PIN_EDGE_ON | trigger;
    LARK_GPIO_PEND(pin / 32) = 1u << (pin % 32);
    restore_irq(old);
}

bool lark_gpio_pending(int pin)
{
    return LARK_GPIO_PEND(pin / 32) & (1u << (pin % 32));
}

void lark_gpio_clear(int pin)
{
    LARK_GPIO_PEND(pin / 32) = 1u << (pin % 32);
}

#define GPIO_IRQS 4     /* pins with a handler at once */

static struct {
    uint8_t pin;
    void (*handler)(void);
} gpio_irqs[GPIO_IRQS];
static bool gpio_irq_held;

static void gpio_irq_update(void)
{
    bool on = false;
    for (int i = 0; i < GPIO_IRQS; i++)
        on |= gpio_irqs[i].handler != NULL;
    if (on && !gpio_irq_held)
        nvic_enable_irq(LARK_IRQ_GPIO);
    else
        nvic_disable_irq(LARK_IRQ_GPIO);
}

void lark_gpio_irq(enum lark_pad_owner owner, int pin, void (*handler)(void))
{
    if (!pad_allowed(owner, pin))
        return;
    int old = disable_irq_save();
    int slot = -1;
    for (int i = 0; i < GPIO_IRQS; i++) {
        if (gpio_irqs[i].handler && gpio_irqs[i].pin == pin) {
            slot = i;
            break;
        }
        if (!gpio_irqs[i].handler && slot < 0)
            slot = i;
    }
    if (slot >= 0) {
        gpio_irqs[slot].pin = pin;
        gpio_irqs[slot].handler = handler;
        gpio_irq_update();
    }
    restore_irq(old);
    if (slot < 0)
        panicf("gpio irq: no slot for GPIO%d", pin);
}

void lark_gpio_irq_hold(bool hold)
{
    int old = disable_irq_save();
    gpio_irq_held = hold;
    gpio_irq_update();
    restore_irq(old);
}

void gpio_irq_handler(void)
{
    uint32_t pend[LARK_GPIO_PORTS];
    for (int p = 0; p < LARK_GPIO_PORTS; p++) {
        pend[p] = LARK_GPIO_PEND(p);
        if (pend[p])
            LARK_GPIO_PEND(p) = pend[p];
    }
    for (int i = 0; i < GPIO_IRQS; i++) {
        void (*handler)(void) = gpio_irqs[i].handler;
        int pin = gpio_irqs[i].pin;
        if (handler && (pend[pin / 32] & 1u << (pin % 32)))
            handler();
    }
}
