/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a plugin saves when the player switches off. */
#ifndef _LIB_AT_POWEROFF_H_
#define _LIB_AT_POWEROFF_H_

/* `save` is called when the player switches off or restarts, also while one
 * of Rockbox's own menus, questions or its keyboard is open, where the plugin
 * sees no SYS_POWEROFF. It runs below that menu, once: the plugin doesn't go
 * on after it. Write and close files, show nothing, and wait for nothing: the
 * power goes off 20 s after the key. NULL: no longer.
 *
 * The end of the plugin takes it back, whichever way it ends
 * (plugin_crt0.c). */
void at_poweroff(void (*save)(void));

#endif
