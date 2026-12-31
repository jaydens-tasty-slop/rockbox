/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What mpegplayer's libmpeg2 takes from config.h and the plugin API's macros,
 * for the PC: no fast memory */
#ifndef HOST_CONFIG_H
#define HOST_CONFIG_H

#define IBSS_ATTR
#define IDATA_ATTR
#define ICONST_ATTR
#define ICODE_ATTR
#define STATICIRAM static
#define DEBUGF(...) do { } while (0)

#endif
