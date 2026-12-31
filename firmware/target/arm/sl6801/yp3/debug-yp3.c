/* SPDX-License-Identifier: GPL-2.0-or-later */
/* System > Debug > View HW info */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "lcd.h"
#include "font.h"
#include "power.h"
#include "powermgmt.h"
#include "core_alloc.h"
#include "storage.h"
#include "mmio-sl6801.h"
#include "pmu-yp3.h"
#include "board-yp3.h"
#include <string.h>

/* The board, what told it, and the installer's board flag (flash
 * 0x1FB000) field by field. */
static int board_lines(int line)
{
#if defined(YP3_VARIANT_A) || defined(YP3_VARIANT_S) || \
    defined(YP3_VARIANT_T28M)
    lcd_putsf(0, line++, "Board %s by build", yp3_board_name(yp3_board()));
#else
    static const char *const sources[] = { "by flag", "by stock", "by boot" };
    static const char *const hows[] = { "?", "stock build", "key test", "app pick", "CLI pick" };
    struct yp3_board_info b;
    yp3_board_info(&b);
    if (b.source == YP3_SOURCE_MEASURED) {
        /* nothing named it: another player's board may measure like these */
        lcd_puts(0, line++, "Board unknown");
        lcd_putsf(0, line++, " runs as %s", yp3_board_name(yp3_board()));
    } else {
        lcd_putsf(0, line++, "Board %s %s", yp3_board_name(yp3_board()), sources[b.source]);
    }
#endif
    lcd_putsf(0, line++, "Charge %u mA, %s", yp3_charge_current_ma(),
              yp3_board_is_known() ? "named" : "unsure");
#if !defined(YP3_VARIANT_A) && !defined(YP3_VARIANT_S) && \
    !defined(YP3_VARIANT_T28M)
    if (b.flag.ignored && !strcmp(b.flag.ignored, "none")) {
        lcd_putsf(0, line++, "Flag  none");
    } else {
        lcd_putsf(0, line++, "Flag  %s, %s", b.flag.id,
                  b.flag.ignored ? "ignored" : "used");
        if (b.flag.ignored)
            lcd_putsf(0, line++, " why  %s", b.flag.ignored);
        lcd_putsf(0, line++, " how  %u %s", b.flag.how,
                  b.flag.how < ARRAYLEN(hows) ? hows[b.flag.how] : "?");
        lcd_putsf(0, line++, " v%u  FIRM %06lx", b.flag.version,
                  (unsigned long)b.flag.firm_len);
    }
    if (b.table_len)
        lcd_putsf(0, line++, "Table %06lx %s", (unsigned long)b.table_len,
                  b.listed >= 0 ? yp3_board_name(b.listed) : "unlisted");
    else
        lcd_putsf(0, line++, "Table no FIRM entry");
#endif
    return line;
}

bool dbg_hw_info(void)
{
    lcd_setfont(FONT_SYSFIXED);
    while (1) {
        int line = 0;
        struct storage_info info;
        lcd_clear_display();
        lcd_putsf(0, line++, "SoC   SL6801 (2x M4)");
        lcd_putsf(0, line++, "CPU   %ld MHz", cpu_frequency / 1000000);
        lcd_putsf(0, line++, "CLK   %08lx", (unsigned long)REG(CLK_CPU));
        lcd_putsf(0, line++, "Batt  %d mV", _battery_voltage());
        lcd_putsf(0, line++, "Power %s%s",
                  power_input_status() ? "USB" : "battery",
                  charging_state() ? ", charging" : "");
        lcd_putsf(0, line++, "PMU boot 24=%02x", yp3_pmu_boot_regs[0]);
        lcd_putsf(0, line++, " 26-29 %02x %02x %02x %02x",
                  yp3_pmu_boot_regs[1], yp3_pmu_boot_regs[2],
                  yp3_pmu_boot_regs[3], yp3_pmu_boot_regs[4]);
        lcd_putsf(0, line++, "Heap  %lu KB free",
                  (unsigned long)core_available() / 1024);
        lcd_putsf(0, line++, "      %lu KB largest",
                  (unsigned long)core_allocatable() / 1024);
        storage_get_info(0, &info);
        lcd_putsf(0, line++, "SD    %lu MB",
                  (unsigned long)((uint64_t)info.num_sectors *
                                  info.sector_size >> 20));
        lcd_putsf(0, line++, "Up    %ld s", current_tick / HZ);
        line = board_lines(line);
        lcd_update();
        int btn = button_get_w_tmo(HZ / 2);
#ifdef YP3_VARIANT_T28M
        if (btn == BUTTON_BACK)         /* Power */
#else
        if (btn == BUTTON_LEFT || btn == BUTTON_SELECT)
#endif
            break;
    }
    lcd_setfont(FONT_UI);
    return false;
}
