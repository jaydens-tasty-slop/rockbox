/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Actions "Lark" SoC (chip ID 0x2351, Cortex-M4F) as used by the TS17 and
 * TS28: memory map and the SoC registers the core target code uses.
 *
 * NOT FROM A DATASHEET: there is none public. Names, addresses and bit
 * meanings come from analysis of the stock firmware and from measurement
 * on the players. A block that one of the Lark clean room's facts covers
 * cites it (L-F-nnnn); the rest were found in the TS17's bring-up, before
 * those facts, and are known by the drivers that use them working on both
 * players. Entries marked GUESS, inferred, or with fields "not decoded"
 * are unverified and may be wrong or misleading; a name says what the
 * register is believed to do, not what a vendor calls it.
 */
#ifndef LARK_H
#define LARK_H

/* Our image runs in place from NOR through the XIP cache: remap entry 0
 * maps LARK_XIP_BASE to the image's NOR offset (stock's fw0_sys is there).
 * Its first sector is the rescue stub (rescue-lark.S); Rockbox follows.
 * (L-F-0012, L-F-0015) */
#define LARK_XIP_BASE       0x10000000
#define LARK_XIP_SIZE       0x001a7000  /* fw0_sys partition */
#define LARK_RESCUE_SIZE    0x00001000  /* one NOR erase sector */

/* SRAM: six separate blocks. The 32 KiB at 0x01024000 is the XIP cache's
 * data array and not usable while XIP runs. (L-F-0021) */
#define LARK_RAM0_BASE      0x01000000  /* 144 KiB, main */
#define LARK_RAM0_SIZE      0x00024000
#define LARK_RAM1_BASE      0x01040000  /* 96 KiB */
#define LARK_RAM1_SIZE      0x00018000
#define LARK_RAM2_BASE      0x01068000  /* 89 KiB */
#define LARK_RAM2_SIZE      0x00016400
#define LARK_RAM3_BASE      0x01100000  /* 96 KiB */
#define LARK_RAM3_SIZE      0x00018000
#define LARK_RAM4_BASE      0x01140000  /* 16 KiB */
#define LARK_RAM4_SIZE      0x00004000
#define LARK_RAM5_BASE      0x01200000  /* 64 KiB */
#define LARK_RAM5_SIZE      0x00010000
/* Block 4 holds no linked section (app-lark.lds): what must outlive a reset
 * sits there by address. Dev builds (LARK_DEV): the run config and log
 * ring, in RAM that a reset into download mode keeps (dev-lark.c; the host
 * reads it there). Failsafe builds: the running mark, two words
 * (system-lark.c). */
#define LARK_DEV_BLOCK      0x01143000
#define LARK_FAILSAFE_MARK  0x01140000

/* PSRAM: 4 MiB behind its own write-back cache (32-byte lines). The
 * bootloader initialises the controller on every boot; remap entry 1 maps
 * it here. The same memory shows uncached at LARK_PSRAM_UNCACHED.
 * (L-F-0019, L-F-0023; the size is a GUESS: at least 3.95 MiB is known) */
#define LARK_PSRAM_BASE     0x18000000
#define LARK_PSRAM_SIZE     0x00400000
#define LARK_PSRAM_UNCACHED 0x1c000000

#define CACHEALIGN_BITS 5               /* the PSRAM cache's line */
#define CACHEALIGN_SIZE 32

/* Macros only below: this header is also preprocessed into the linker
 * script and included by assembler. */
#define LARK_REG(a) (*(volatile unsigned long *)(a))

/* Watchdog: bit 0 feeds, bits 3:1 the period code c (176 ms << c; c = 7
 * resets at once), bit 4 enables. (L-F-0017) */
#define LARK_WDT_CTL        LARK_REG(0x4000c020)
#define LARK_WDT_FEED       (1u << 0)
#define LARK_WDT_PERIOD(c)  ((c) << 1)
#define LARK_WDT_PERIOD_MASK (7u << 1)
#define LARK_WDT_ENABLE     (1u << 4)
#define LARK_WDT_RESET_NOW  7
#define LARK_WDT_RECOVERY   6           /* ~11 s: the recovery watchdog's (the
                                         * rescue stub's, crt0-lark.S's) */

/* Boot mode word, kept across resets: the bootloader enters USB download
 * mode when it finds LARK_BOOT_ADFU here, and clears it. (L-F-0017) */
#define LARK_BOOT_MODE      LARK_REG(0x4000c03c)
#define LARK_BOOT_ADFU      0x42520100

/* XIP/PSRAM address remap: 8 entries of 2 MiB windows (PSRAM's spans more);
 * [+0] = virtual base | 0xf (bit 0 enables), [+4] = device offset.
 * (L-F-0015) */
#define LARK_REMAP_VIRT(n)  LARK_REG(0x40010300 + 8 * (n))
#define LARK_REMAP_OFFS(n)  LARK_REG(0x40010304 + 8 * (n))
#define LARK_REMAP_ON       0xf
#define LARK_REMAP_PSRAM    1           /* the entry the bootloader uses */
#define LARK_REMAP_WINDOW   2           /* lark_nor_window() */
#define LARK_WINDOW_BASE    0x13000000
#define LARK_WINDOW_SIZE    0x00200000

/* XIP cache: writing 1 drops every line; bit 0 reads 1 until done */
#define LARK_XIP_CACHE_INV  LARK_REG(0x40014004)
#define LARK_XIP_CACHE_INV_GO (1u << 0)

/* PSRAM cache operations: write a command, poll bit 0 clear. Per line the
 * command carries the line's PSRAM offset; bit 4 writes back, bit 3
 * invalidates, bit 2 selects one line, bit 0 starts. */
#define LARK_PSRAM_CACHE_OP LARK_REG(0x40018004)
#define LARK_PSRAM_CACHE_WB   (1u << 4)
#define LARK_PSRAM_CACHE_INV  (1u << 3)
#define LARK_PSRAM_CACHE_LINE (1u << 2)
#define LARK_PSRAM_CACHE_GO   (1u << 0)

/* CPU clock: source in bits 2:0 (2: the PLL), divider code in bits 7:4
 * (n: /(n + 1); 0xe: x10/15), bit 8 set above 112 MHz. The core voltage
 * is 450 + 50 n mV in bits 3:0 of LARK_VDD; it settles in 33 us. PSRAM's
 * delay chain (bits 11:8 and 7:4 of LARK_PSRAM_DELAY) must suit the core
 * voltage: set it after raising the voltage, before lowering it.
 * (L-F-0020, L-F-0022, L-F-0026) */
#define LARK_SYSCLK         LARK_REG(0x40001000)
#define LARK_SYSCLK_MASK    0x3f7u
#define LARK_SYSCLK_PLL     2u
#define LARK_SYSCLK_DIV(n)  ((uint32_t)(n) << 4)
#define LARK_SYSCLK_DIV_2_3 0xeu            /* the divider code for x10/15 */
#define LARK_SYSCLK_FAST    (1u << 8)
#define LARK_SYSCLK_FAST_HZ 112000000       /* the rate above which FAST is set */
/* The CPU's rate from divider code N, from the PLL */
#define LARK_SYSCLK_HZ(n) \
    ((n) == LARK_SYSCLK_DIV_2_3 ? LARK_PLL_HZ / 15 * 10 : LARK_PLL_HZ / ((n) + 1))
#define LARK_VDD            LARK_REG(0x40004004)
#define LARK_VDD_MASK       0xfu
#define LARK_VDD_MV(mv)     (((mv) - 450) / 50)
#define LARK_VDD_SETTLE_US  33
#define LARK_PSRAM_DELAY    LARK_REG(0x4002c018)
#define LARK_PSRAM_DELAY_MASK 0xff0u
#define LARK_PSRAM_DELAY_AB(a, b) ((uint32_t)(a) << 8 | (uint32_t)(b) << 4)

/* Clocks and resets: module n < 32 has clock enable bit n in LARK_CLKEN0
 * and reset bit n in LARK_RESET0 (0 holds it in reset); module n >= 32 bit
 * n - 32 of LARK_CLKEN1 and LARK_RESET1.
 * (L-F-0041; the modules' bits L-F-0001, L-F-0026) */
#define LARK_RESET0         LARK_REG(0x40000000)
#define LARK_RESET1         LARK_REG(0x40000004)
#define LARK_CLKEN0         LARK_REG(0x40001004)
#define LARK_CLKEN1         LARK_REG(0x40001008)
#define LARK_CLK_LCD        LARK_REG(0x40001034)  /* (div - 1) | ON, of the PLL */
#define LARK_CLK_LCD_ON     (1u << 8)
#define LARK_PLL_HZ         192000000
/* The fixed 32 MHz clock the timers, I2C and SD's slow mode count from
 * (its source not decoded) */
#define LARK_CLK32M_HZ      32000000
#define LARK_MODULE_DMA     0
#define LARK_MODULE_SD0     1
#define LARK_MODULE_USB     10
#define LARK_RESET_USB2     11              /* USB's second reset, no clock */
#define LARK_MODULE_LCD     14
#define LARK_MODULE_PWM     17
#define LARK_MODULE_TIMER   18
#define LARK_MODULE_DAC     34
#define LARK_MODULE_ADC     35              /* also holds the audio reference */

/* Interrupts (NVIC numbers) and DMA channels, and who takes them. Every
 * interrupt runs at the reset priority (nothing sets one): none preempts
 * another, and of several pending the lowest number runs first, so the
 * tick goes ahead of the audio DMA. The tone soak plays so without a
 * dropout (TS28, 2026-11-19); a handler grown long delays the audio
 * behind it. A priority set later goes here, with its reason.
 *   3     the tick, TIMER1 (system-lark.c)
 *   0x0b  USB (usb-drv-lark.c)
 *   0x1d  DMA channel 2: playback (pcm-lark.c)
 *   0x1f  DMA channel 4: capture (capture-lark.c)
 *   0x25  GPIO: latched pins (gpio-lark.c: the panel's TE, touch)
 *   0x38  Bluetooth's controller (bt-lark.c)
 * DMA channels 1 (the LCD) and 3 (SD) are polled. */
#define LARK_IRQ_TIMER1     3
#define LARK_IRQ_USB        0xb
#define LARK_IRQ_DMA(n)     (0x1b + (n))    /* channels 0 and 2..8 */
#define LARK_IRQ_GPIO       0x25            /* pins with LARK_PIN_EDGE_ON (below) */
#define LARK_IRQ_BT         0x38
#define LARK_DMA_CH_LCD     1               /* the one with line mode */
#define LARK_DMA_CH_PCM     2
#define LARK_DMA_CH_SD      3
#define LARK_DMA_CH_CAPTURE 4

/* Memory clock sources; bit 8 of SRC1 is on while USB runs */
#define LARK_MEMCLKSRC1     LARK_REG(0x400010c4)
#define LARK_MEMCLKSRC1_USB (1u << 8)

/* USB device controller: byte registers, offsets in usb-drv-lark.c */
#define LARK_USB_BASE       0x40050000

/* Timer 1: counts LARK_TIMER1_LOAD ticks of 32 MHz down. At 0 it sets
 * CTL_EXPIRED (write 1 to clear), which holds IRQ 3 pending while CTL_IRQ
 * is on: clearing it in the NVIC alone does not. With CTL_RELOAD it starts
 * over from LOAD by itself, a period of exactly LOAD ticks; without, it
 * stays at 0. CTL_EXPIRED written alone stops it and clears it. CTL_EN's
 * role is inferred, the rest measured. */
#define LARK_TIMER1_CTL     LARK_REG(0x4000c120)
#define LARK_TIMER1_LOAD    LARK_REG(0x4000c124)
#define LARK_TIMER1_COUNT   LARK_REG(0x4000c128)
#define LARK_TIMER_CTL_EXPIRED (1u << 0)
#define LARK_TIMER_CTL_IRQ  (1u << 1)
#define LARK_TIMER_CTL_RELOAD (1u << 2)
#define LARK_TIMER_CTL_EN   (1u << 5)
#define LARK_TIMER_CTL_STOP LARK_TIMER_CTL_EXPIRED
#define LARK_TIMER_CTL_PERIODIC \
    (LARK_TIMER_CTL_EN | LARK_TIMER_CTL_RELOAD | LARK_TIMER_CTL_IRQ)
#define LARK_TIMER_HZ       LARK_CLK32M_HZ
#define LARK_CLK_TIMER1     LARK_REG(0x40001044)  /* 0: the 32 MHz clock */

/* RTC_0: a binary calendar in 10 ms steps, counting crystal time while
 * the SoC is powered. A watchdog reset keeps it; a power-off resets it
 * (CTL reads 0x80, the date 2000-01-01, CLK 0x48c). Started by: CTL = 1,
 * CLK = 0, 500 us, CLK = CLK_CFG, then CTL |= INIT, CTL |= RUN. The time
 * is written with RUN clear. */
#define LARK_RTC_CTL        LARK_REG(0x4000c000)
#define LARK_RTC_CTL_ALARM_PEND (1u << 0)   /* write 1 to clear */
#define LARK_RTC_CTL_RUN    (1u << 4)
#define LARK_RTC_CTL_INIT   (1u << 17)      /* meaning not decoded */
#define LARK_RTC_MS         LARK_REG(0x4000c014)  /* 6:0, 10 ms units */
#define LARK_RTC_DHMS       LARK_REG(0x4000c018)  /* hour 20:16 min 13:8 sec 5:0 */
#define LARK_RTC_YMD        LARK_REG(0x4000c01c)  /* year-2000 22:16 month 11:8 day 4:0 */
#define LARK_RTC_CLK        LARK_REG(0x4000c1d0)
#define LARK_RTC_CLK_CFG    0xcc1u

/* DMA: 10 channels; 1 and 9 are reserved by stock. Pending (write 1 to
 * clear) and interrupt enable have DONE(n) and HALF(n) per channel.
 * Peripherals are selected by a slot number; a FIFO slot needs no address.
 * Transfers are under 512 KiB. */
#define LARK_DMA_PEND       LARK_REG(0x4001c000)
#define LARK_DMA_IE         LARK_REG(0x4001c004)
#define LARK_DMA_DONE(n)    (1u << (n))
#define LARK_DMA_HALF(n)    (1u << ((n) + 16))
#define LARK_DMA_CTL(n)     LARK_REG(0x4001c100 + 0x100 * (n))
#define LARK_DMA_START(n)   LARK_REG(0x4001c104 + 0x100 * (n))
#define LARK_DMA_GO         (1u << 0)       /* reads 1 until done */
#define LARK_DMA_SRC(n)     LARK_REG(0x4001c108 + 0x100 * (n))
#define LARK_DMA_DST(n)     LARK_REG(0x4001c110 + 0x100 * (n))
#define LARK_DMA_LEN(n)     LARK_REG(0x4001c118 + 0x100 * (n))
#define LARK_DMA_REMAIN(n)  LARK_REG(0x4001c11c + 0x100 * (n))
#define LARK_DMA_CTL_TO_SLOT(s) (((s) << 8) | 0x8000u)  /* memory to slot */
#define LARK_DMA_CTL_FROM_SLOT(s) ((s) | 0x80u)         /* slot to memory */
#define LARK_DMA_CTL_BURST1 (1u << 17)      /* single words, for one-word FIFOs */
#define LARK_DMA_CTL_RELOAD (1u << 18)
#define LARK_DMA_CTL_16BIT  (1u << 20)
#define LARK_DMA_CTL_LINES  (1u << 24)      /* use the line registers */
#define LARK_DMA_SLOT_SD0   5               /* SD host 0's FIFO window */
#define LARK_DMA_SLOT_DAC0  0xb             /* DAC FIFO0 */
#define LARK_DMA_SLOT_LCD   0x16
/* Line mode, for the one channel that uses it: LINE_COUNT lines of
 * LINE_BYTES each, starting LINE_STRIDE bytes apart */
#define LARK_DMA_LINE_BYTES  LARK_REG(0x4001cc00)
#define LARK_DMA_LINE_COUNT  LARK_REG(0x4001cc04)
#define LARK_DMA_LINE_STRIDE LARK_REG(0x4001cc08)

/* Audio clocks. An audio PLL runs in the 44.1 kHz family (FAMILY_44) or
 * the 48 kHz one; the DAC clock divides it. (L-F-0001, L-F-0002) */
#define LARK_AUDIO_PLL0     LARK_REG(0x40000128)
#define LARK_AUDIO_PLL_MASK 0xfu
#define LARK_AUDIO_PLL_44   0x14u           /* enabled, 44.1 kHz family */
#define LARK_AUDIO_PLL_48   0x1cu           /* enabled, 48 kHz family */
#define LARK_CLK_DAC        LARK_REG(0x40001098)
#define LARK_CLK_DAC_DIV_MASK 0x1ffu        /* div [3:0], pre [7:4], PLL [8] */
#define LARK_CLK_DAC_DIV_OSR2 3u            /* OSR 2, both rates (L-F-0002) */
#define LARK_CLK_DAC_FIFO   (1u << 24)      /* on while FIFO0 feeds the DAC */
#define LARK_AVDDLDO_CTL    LARK_REG(0x4000011c)
#define LARK_AVDDLDO_BIT4   (1u << 4)       /* cleared before the DAC powers up */

/* Low half 0x8e60 gives an FM tuner its 24 MHz reference; it reads 0 from
 * reset, and the tuner never finishes a tune without it. Fields not
 * decoded. (L-F-0040's GUESS, measured) */
#define LARK_CLKOUT         LARK_REG(0x40000160)
#define LARK_CLKOUT_MASK    0xffffu
#define LARK_CLKOUT_24MHZ   0x8e60u

/* Oscillators. HOSC_CTL bits 31:24 and 23:16 and HOSCLDO_CTL bits 23:16
 * hold the crystal's load capacitance (the ROM leaves 0x64; a per-unit
 * trim is in the eFuse). Other fields not decoded. */
#define LARK_HOSC_CTL       LARK_REG(0x40000100)
#define LARK_HOSC_CAP_MASK  0xffff0000u
#define LARK_HOSC_CAP(c)    ((uint32_t)(c) << 16 | (uint32_t)(c) << 24)
#define LARK_HOSC_TRIM      0x7030u         /* the low half for a trim */
#define LARK_HOSCLDO_CTL    LARK_REG(0x40000104)
#define LARK_HOSCLDO_HIGH   0xffff0000u
#define LARK_HOSCLDO_CAP(c) ((uint32_t)(c) << 16)
#define LARK_HOSCLDO_TRIM   0x0164000cu     /* first, for a trim */
#define LARK_HOSCLDO_BIT24  (1u << 24)      /* set again 10 us after the cap */
#define LARK_LOSC_CTL       LARK_REG(0x40000110)
#define LARK_LOSC_ON        (1u << 0)

/* Bluetooth controller: a CPU of its own with a ROM, module 56 (reset bit
 * 24 of LARK_RESET1; clocks bits 28:24 of LARK_CLKEN1), RAM at
 * LARK_RAM5_BASE for its patch and LARK_RAM2_BASE shared with us. */
#define LARK_MODULE_BT      56
#define LARK_CLKEN1_BT      (0x1fu << 24)
#define LARK_PWRGATE        LARK_REG(0x40004030)
#define LARK_PWRGATE_BT_MASK (3u << 27)
#define LARK_PWRGATE_BT_ON  (2u << 27)
#define LARK_PWRGATE_BT_OFF (1u << 27)
#define LARK_MEMCLKEN1      LARK_REG(0x400010b4)
#define LARK_MEMCLK_BT      (1u << 16)  /* SRC1: RAM5 clocked for the controller */
#define LARK_CLK_BT0        LARK_REG(0x400010d0)
#define LARK_CLK_BT1        LARK_REG(0x400010d4)
#define LARK_CLK_BT_ON      7u          /* in both; fields not decoded */
#define LARK_BT_DOORBELL    LARK_REG(0x40003010)  /* 0 then 1: work for it */
#define LARK_BT_IRQ_CLEAR   LARK_REG(0x4000301c)  /* write 1 */

/* I2C masters 0 (base 0x40048000, module 27) and 1 (0x4004c000, 28): an
 * 8-byte FIFO each way; a transfer of up to 255 data bytes runs from CMD.
 * FIFOCTL_RESET bits clear themselves. (L-F-0032, L-F-0041) */
#define LARK_I2C_BASE(n)    (0x40048000 + 0x4000 * (n))
#define LARK_MODULE_I2C(n)  (27 + (n))
#define LARK_I2C_CTL        0x00
#define LARK_I2C_CLKDIV     0x04    /* 32 MHz / (16 * bus rate) */
#define LARK_I2C_STAT       0x08
#define LARK_I2C_TX         0x10
#define LARK_I2C_RX         0x14
#define LARK_I2C_CMD        0x18
#define LARK_I2C_FIFOCTL    0x1c
#define LARK_I2C_FIFOSTAT   0x20
#define LARK_I2C_DATCNT     0x24
#define LARK_I2C_CTL_MASTER 0x180060u
#define LARK_I2C_STAT_CLEAR 0xffu
#define LARK_I2C_STAT_BUSERR (1u << 1)
#define LARK_I2C_CMD_XFER   0x8f03u         /* address byte, then the data */
#define LARK_I2C_FIFOCTL_RESET 0x6u
#define LARK_I2C_FS_DONE    (1u << 0)
#define LARK_I2C_FS_NACK    (1u << 1)
#define LARK_I2C_FS_RX_EMPTY (1u << 2)
#define LARK_I2C_FS_TX_DONE (1u << 4)       /* after DONE, for a write */
#define LARK_I2C_FS_TX_FULL (1u << 5)

/* DAC (sigma-delta, headphone output). FIFO0 takes 32-bit MSB-aligned
 * samples from the CPU, or 16-bit ones by DMA, L then R. The PCM buffer
 * count reads LARK_DAC_PCM_EMPTY with nothing queued.
 * (L-F-0004, L-F-0005, L-F-0006) */
#define LARK_DAC_DIGCTL     LARK_REG(0x4005c000)
#define LARK_DAC_FIFOCTL    LARK_REG(0x4005c004)
#define LARK_DAC_STAT       LARK_REG(0x4005c008)
#define LARK_DAC_FIFO0      LARK_REG(0x4005c00c)
#define LARK_DAC_PCMCTL     LARK_REG(0x4005c014)
#define LARK_DAC_PCMSTAT    LARK_REG(0x4005c018)
#define LARK_DAC_THR_HE     LARK_REG(0x4005c01c)
#define LARK_DAC_THR_HF     LARK_REG(0x4005c020)
#define LARK_DAC_VOL_L      LARK_REG(0x4005c02c)
#define LARK_DAC_VOL_R      LARK_REG(0x4005c030)
#define LARK_DAC_ANALOG0    LARK_REG(0x4005c03c)
#define LARK_DAC_ANALOG1    LARK_REG(0x4005c040)
#define LARK_DAC_ANALOG2    LARK_REG(0x4005c044)
/* In the ADC block: the audio reference (REF_LDO_CTL), which the DAC needs
 * (L-F-0003) */
#define LARK_REF_LDO_CTL    LARK_REG(0x4005c148)

/* ADC: four channels (ADC0..3), each on a selected analog input, into one
 * FIFO that DMA slot LARK_DMA_SLOT_ADC0 reads (16-bit samples; with two
 * channels on, a frame holds both). The analog words' bits are not named;
 * capture-lark.c has the values. (L-F-0043, L-F-0050, L-F-0051) */
#define LARK_ADC_CHANNELS   4
#define LARK_ADC_DIGCTL     LARK_REG(0x4005c100)
#define LARK_ADC_CH_DIGCTL(n) LARK_REG(0x4005c104 + 4 * (n))
#define LARK_ADC_FIFOCTL    LARK_REG(0x4005c114)
#define LARK_ADC_FIFO0      0x4005c11c
#define LARK_ADC_CTL(n)     LARK_REG(0x4005c130 + 4 * (n))
#define LARK_ADC_BIAS       LARK_REG(0x4005c140)
#define LARK_ADC_VMIC       LARK_REG(0x4005c144)
#define LARK_CLK_ADC        LARK_REG(0x4000109c)
#define LARK_DMA_SLOT_ADC0  0xb             /* the DAC FIFO0's slot, the other way */
#define LARK_DAC_DIGCTL_RUN 0x3u            /* digital path on */
#define LARK_DAC_DIGCTL_CFG_MASK 0x006001ffu /* RUN, rate and channel mode */
#define LARK_DAC_DIGCTL_OSR2 0x88u          /* stereo, rate for 44.1/48 kHz */
#define LARK_DAC_DIGCTL_FIFO0 (1u << 17)    /* FIFO0 feeds the digital path */
#define LARK_DAC_DIGCTL_FIFO1 (1u << 18)
#define LARK_DAC_FIFO0_MASK 0xffffu
#define LARK_DAC_FIFO0_CPU  0x7301u         /* enabled, CPU writes */
#define LARK_DAC_FIFO0_DMA16 0x7393u        /* enabled, DMA, 16-bit */
#define LARK_DAC_STAT_ROOM  0x3eu           /* nonzero: FIFO0 has room */
#define LARK_DAC_PCM_COUNT  0xfffu
#define LARK_DAC_PCM_EMPTY  0x800u
#define LARK_DAC_PCM_ROOM   0xffeu          /* nonzero: room for a sample */
/* The PCM buffer's set-up values (firmware analysis; their fields are not
 * decoded) */
#define LARK_DAC_PCMCTL_CFG_MASK 0xf0u
#define LARK_DAC_PCMCTL_CFG 0x20u
#define LARK_DAC_THR_HE_INIT 0x1e0u
#define LARK_DAC_THR_HF_INIT 0x1f0u
#define LARK_DAC_PCMSTAT_INIT 0xf0000u      /* bits 19:16 set */
#define LARK_DAC_VOL_LEVEL  0xffu           /* 0.375 dB steps */
#define LARK_DAC_VOL_0DB    0xbfu
#define LARK_DAC_VOL_FADE   (7u << 8)
#define LARK_DAC_VOL_DONE   (1u << 22)      /* level reached; write 1 to clear */
#define LARK_DAC_A0_MUTE    (1u << 5)

/* PWM: channel n's clock select at LARK_PWM_CLK(n) (0: 8 kHz, inferred)
 * (L-F-0030, L-F-0041) */
#define LARK_PWM_CLK(n)     LARK_REG(0x40001054 + 4 * (n))
#define LARK_PWM_CTL(n)     LARK_REG(0x40060000 + ((n) << 8))
#define LARK_PWM_PERIOD(n)  LARK_REG(0x40060014 + ((n) << 8))
#define LARK_PWM_DUTY(n)    LARK_REG(0x40060018 + ((n) << 8))
#define LARK_PWM_CTL_HIGH   (1u << 2)   /* output high for the duty part */
#define LARK_PWM_CTL_START  (3u << 3)

/* SD0 clock: 32 MHz / ((value & 0x3f) + 1), further / 128 with DIV128;
 * with PLL, the PLL / ((value & 0x3f) + 1) instead. (L-F-0024, L-F-0026) */
#define LARK_CLK_SD0        LARK_REG(0x40001010)
#define LARK_CLK_SD_DIV128  (1u << 6)
#define LARK_CLK_SD_PLL     (1u << 8)
#define LARK_CLK_SD_BASE_HZ LARK_CLK32M_HZ

/* SD/MMC host 0 (L-F-0024) */
#define LARK_SD_EN          LARK_REG(0x40054000)  /* [1:0] bus width: 0 1-bit, 1 4-bit */
#define LARK_SD_EN_WIDTH_MASK 3u
#define LARK_SD_EN_4BIT     1u
#define LARK_SD_EN_INIT     0x180u          /* bit 7 enable; bit 8 not decoded */
#define LARK_SD_EN_DMA      (1u << 6)       /* the FIFO window asks for DMA */
#define LARK_SD_CTL         LARK_REG(0x40054004)
/* The low bits: what the command expects back (the field's width not
 * decoded) */
#define LARK_SD_CTL_NO_RSP  0u
#define LARK_SD_CTL_SHORT   1u              /* R1, R3, R6, R7 */
#define LARK_SD_CTL_LONG    2u              /* R2 */
#define LARK_SD_CTL_BUSY    3u              /* R1b */
#define LARK_SD_CTL_READ    4u              /* R1, then data in */
#define LARK_SD_CTL_WRITE   5u              /* R1, then data out */
#define LARK_SD_CTL_DATA    (1u << 6)
#define LARK_SD_CTL_START   (1u << 7)       /* reads 1 until done */
#define LARK_SD_CTL_BUSYWAIT (1u << 12)     /* wait for DAT0 to rise */
#define LARK_SD_CTL_DELAY(d) ((d) << 16)  /* by bus clock: sd-lark.c */
#define LARK_SD_CTL_FIXED   (8u << 20)      /* not decoded */
#define LARK_SD_STATE       LARK_REG(0x40054008)
#define LARK_SD_ST_CMD_CRC  (1u << 0)
#define LARK_SD_ST_RD_CRC   (1u << 1)
#define LARK_SD_ST_WR_CRC   (1u << 2)
#define LARK_SD_ST_NO_RSP   (1u << 4)
#define LARK_SD_ST_DMA      (1u << 6)       /* set for a DMA transfer, with ... */
#define LARK_SD_ST_DMA_9    (1u << 9)       /* ... this clear (neither decoded) */
#define LARK_SD_ST_DAT0     (1u << 7)
#define LARK_SD_ST_FIFO     (1u << 12)      /* a word can move through the FIFO */
#define LARK_SD_CMD         LARK_REG(0x4005400c)
#define LARK_SD_ARG         LARK_REG(0x40054010)
#define LARK_SD_RSP(n)      LARK_REG(0x40054014 + 4 * (n))  /* the token, low bits first */
#define LARK_SD_FIFO_DATA   LARK_REG(0x40054028)
#define LARK_SD_BLK_SIZE    LARK_REG(0x4005402c)
#define LARK_SD_BLK_NUM     LARK_REG(0x40054030)

/* Pins and GPIO: pin n is bit n % 32 of port n / 32 (A, B, C). */
#define LARK_PIN_CTL(n)     LARK_REG(0x40068004 + 4 * (n))
#define LARK_PIN_FUNC_MASK  0x3fu           /* 0: GPIO */
#define LARK_PIN_OUT_EN     (1u << 6)
#define LARK_PIN_IN_EN      (1u << 7)
#define LARK_PIN_PAD_MASK   (0x7fu << 8)
/* Four always-on pads apart from GPIOA..C, with the pin-control layout
 * above (and an interrupt-pending bit 24). They keep their setting while
 * the player is off; the two that stock never writes read 0x10 (TS17).
 * The key ladder reaches the PMU ADC only with pad 1 at function 1
 * (L-F-0065; measured on the TS17: at 0x10 no ladder key moves it). */
#define LARK_AON_PIN_CTL(n) LARK_REG(0x40068300 + 4 * (n))
#define LARK_AON_PIN_LADDER 1
#define LARK_AON_LADDER_FUNC 1u
#define LARK_GPIO_OUT(p)    LARK_REG(0x40068200 + 4 * (p))
#define LARK_GPIO_SET(p)    LARK_REG(0x40068210 + 4 * (p))
#define LARK_GPIO_CLR(p)    LARK_REG(0x40068220 + 4 * (p))
#define LARK_GPIO_IN(p)     LARK_REG(0x40068230 + 4 * (p))
/* Edge detect (measured on GPIO35): with LARK_PIN_EDGE_ON in
 * a pin's control and the trigger field 0, a rising edge sets the pin's
 * bit in LARK_GPIO_PEND (write 1 to clear), also with the GPIO interrupt
 * (IRQ 0x25) off. The roles of the two EDGE_ON bits are not split.
 * Trigger field values (measured on GPIO35, 2026-11-10): 0 rising,
 * 1 falling, 2 both edges, 3 high level, 4 low level (a level one sets
 * again after a clear while the level holds), 5-7 never set. */
#define LARK_PIN_EDGE_MASK  0x2f00000u
#define LARK_PIN_EDGE_ON    0x2100000u      /* stock's value; trigger 23:21 = 0: rising */
#define LARK_PIN_EDGE_RISING  (0u << 21)
#define LARK_PIN_EDGE_FALLING (1u << 21)
#define LARK_GPIO_PEND(p)   LARK_REG(0x40068240 + 4 * (p))
#define LARK_GPIO_PORTS     3               /* GPIO0-95; the boards use up to GPIO64 */

/* LCD controller, MCU (8080) bus. LARK_LCD_CPU_CTL's low bits select what a
 * LARK_LCD_DATA store sends; setting LATCH ends a command or its
 * parameters. A frame by DMA: select the DMA source, size the window in
 * DISP_SIZE, set GO; PENDING (write back what was read) reports the end.
 * (L-F-0028, L-F-0054) */
#define LARK_LCD_CTL        LARK_REG(0x40064000)
#define LARK_LCD_DISP_SIZE  LARK_REG(0x40064008)  /* (h-1) << 16 | (w-1) */
#define LARK_LCD_CPU_CTL    LARK_REG(0x4006401c)
#define LARK_LCD_DATA       LARK_REG(0x40064020)
#define LARK_LCD_CPU_CLK    LARK_REG(0x40064024)
#define LARK_LCD_PENDING    LARK_REG(0x40064048)
#define LARK_LCD_CTL_MCU_RGB565 0x10009u
#define LARK_LCD_CPU_INIT   0x21u           /* bits not decoded */
#define LARK_LCD_CPU_SEL_MASK 0x3fu
#define LARK_LCD_CPU_LATCH  0x01u
#define LARK_LCD_CPU_CMD    0x02u
#define LARK_LCD_CPU_PARAM  0x12u
#define LARK_LCD_CPU_PIXEL  0x30u           /* one RGB565 pixel per store */
#define LARK_LCD_CPU_SRC_MASK 0x4c10u       /* clear: the CPU feeds pixels */
/* Clearing SRC_MASK leaves its bit 30 set, and then command and parameter
 * stores went out as pixel data (each window's 11 bytes shifted the picture
 * 5.5 pixels on): restore the whole register after a DMA frame */
#define LARK_LCD_CPU_SRC_DMA  0x40000018u
#define LARK_LCD_CPU_FMT_MASK 0x07000010u   /* RGB565 sets none */
#define LARK_LCD_CPU_HALFWORD (1u << 14)    /* source 2 mod 4 */
#define LARK_LCD_CPU_GO     (1u << 31)
#define LARK_LCD_PEND_DONE  (1u << 2)       /* ~10 us after the DMA's last word */

/* eFuse, read only. Once loaded (the boot ROM loads them), writing the read
 * key makes the words readable. Nothing else may be written to this block.
 * (L-F-0025, L-F-0026) */
#define LARK_EFUSE_CTL      LARK_REG(0x40008000)
#define LARK_EFUSE_LOADED   (1u << 0)
#define LARK_EFUSE_READABLE (1u << 1)
#define LARK_EFUSE_KEY      LARK_REG(0x4000800c)
#define LARK_EFUSE_KEY_READ 0x4b4559
#define LARK_EFUSE_WORD(n)  LARK_REG(0x4000800c + 4 * (n))
#define LARK_CLKEN0_EFUSE   (1u << 31)

/* PMU (L-F-0016, L-F-0039) */
#define LARK_PMU_DET        LARK_REG(0x40004010)  /* bit 0: DC5V present */
#define LARK_PMU_DET_DC5V   (1u << 0)
/* Set at each tick of the 8 Hz counter (inferred), write 1 to clear: the
 * PMU's slow domain has clocked once it is set again */
#define LARK_PMU_DET_TICK8  (1u << 12)
/* Charger: constant current up to the CV level, with no stop of its own.
 * Current levels 0..9 = 10..100 mA in 10 mA steps, 10..15 = 120, 140, 160,
 * 180, 200, 240 mA; CV level n = 4137.5 + 12.5 n mV nominal (a per-unit
 * trim of about one level applies). STOP forces CV to 3.3 V. Bit 10's
 * polarity is unknown: leave it alone.
 * (L-F-0037, L-F-0042, L-F-0044, L-F-0047) */
#define LARK_CHG_CTL        LARK_REG(0x40004100)
#define LARK_CHG_CURRENT_MASK 0xfu
#define LARK_CHG_CURRENT(n) ((uint32_t)(n) << 0)
#define LARK_CHG_CV_MASK    (0x1fu << 5)
#define LARK_CHG_CV(n)      ((uint32_t)(n) << 5)
#define LARK_CHG_STOP       (1u << 19)
/* Power-off: the wake sources, then any write to LARK_PMU_OFF. WAKE_DC5V
 * (inferred: wake when DC5V is plugged in) stays clear while it is in.
 * (L-F-0038; the on/off key L-F-0031, L-F-0039) */
#define LARK_PMU_OFF        LARK_REG(0x4000410c)
#define LARK_PMU_WAKE       LARK_REG(0x40004110)
#define LARK_PMU_WAKE_BASE  0x111u
#define LARK_PMU_WAKE_DC5V  (1u << 2)
#define LARK_PMU_KEY        LARK_REG(0x40004108)  /* bit 17: on/off key held */
#define LARK_PMU_KEY_ONOFF  (1u << 17)
/* Wake reasons, write 1 to clear. The PMU's registers take effect after
 * LARK_PMU_SETTLE_US. (L-F-0038) */
#define LARK_PMU_WAKE_PD    LARK_REG(0x40004114)
#define LARK_PMU_WAKE_ALARM (1u << 4)
#define LARK_PMU_SETTLE_US  300

/* The PMU's 8 Hz counter: its RC oscillator (~33.9 kHz here) / 4096, so
 * ~8.28 Hz on this unit. It keeps counting through power-off, when RTC_0
 * stops. ON is its enable; the count runs 1..COUNT8_MASK, then 1 again.
 * The alarm matches ALARM8's low bits (the others are kept). In power-off it
 * sets WAKE_PD bit 4 and wakes the player, with that bit set in both
 * LARK_PMU_INTMASK (stock mirrors its wake sources there; no PMU interrupt
 * reaches the NVIC here) and LARK_PMU_WAKE (0x111 has it). While on it sets
 * only ALARM8_FIRED, within ~0.5 s; writing WAKE_PD bit 4 clears that (writes
 * to ALARM8 do not), and a watchdog reset keeps it. */
#define LARK_PMU_COUNT8     LARK_REG(0x40004118)
#define LARK_PMU_COUNT8_ON  (1u << 26)
#define LARK_PMU_COUNT8_MASK 0x3ffffffu
#define LARK_PMU_COUNT8_PERIOD LARK_PMU_COUNT8_MASK    /* counts from 1 */
#define LARK_PMU_ALARM8     LARK_REG(0x4000411c)
#define LARK_PMU_ALARM8_FIRED (1u << 26)    /* matched while on */
#define LARK_PMU_INTMASK    LARK_REG(0x40004040)

/* PMU ADC: channel n is enabled by bit n of LARK_PMUADC_CTL and sampled
 * continuously while RUN is set; bit n of LARK_PMUADC_PEND (write 1 to
 * clear) marks a new sample in LARK_PMUADC_DATA(n). Channel 1 is the
 * battery, channel 5 the key ladder; both 14 bits (L-F-0031, L-F-0036,
 * L-F-0048, L-F-0049). */
#define LARK_PMUADC_CTL     LARK_REG(0x40004200)
#define LARK_PMUADC_RUN     (1u << 23)
#define LARK_PMUADC_PEND    LARK_REG(0x40004208)
#define LARK_PMUADC_DATA(n) LARK_REG(0x40004210 + 4 * (n))
#define LARK_PMUADC_BAT     1
#define LARK_PMUADC_KEYS    5
#define LARK_PMUADC_BITS    14
#define LARK_PMUADC_MASK    ((1u << LARK_PMUADC_BITS) - 1)
#define LARK_PMUADC_BAT_MV  4800                /* the battery's full scale */
/* The battery's per-unit offset: a signed field, in units of 16 counts
 * (L-F-0036, L-F-0049) */
#define LARK_EFUSE_BAT_WORD     6
#define LARK_EFUSE_BAT_SHIFT    5               /* bits 9:5 */
#define LARK_EFUSE_BAT_BITS     5
#define LARK_EFUSE_BAT_UNIT     16

#endif /* LARK_H */
