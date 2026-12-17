/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LARK_BOOT_H
#define LARK_BOOT_H

/* The next reset (system_reboot(), the watchdog's) lands in USB download
 * mode, where the host tools reach the player. Apart from system-target.h:
 * plugin.h's view of the headers is the modules' build ID (apps.make). */
void lark_next_boot_download_mode(void);

#ifdef LARK_FAILSAFE
/* The running mark (system-lark.c): check and set at boot, called from
 * crt0 before data and bss exist; wiped before every deliberate end */
void lark_failsafe_boot(void);
void lark_failsafe_clear(void);
/* The PMU's power-off now, from any context: registers and the stack only
 * (power-lark.c). Returns if the player stays on (a held on/off key). */
void lark_power_cut(void);
#endif

#endif /* LARK_BOOT_H */
