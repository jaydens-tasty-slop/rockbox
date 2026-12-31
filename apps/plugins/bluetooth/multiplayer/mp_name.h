/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The name other players see, one for all plugins that use the link */
#ifndef MP_NAME_H
#define MP_NAME_H

#include <stdbool.h>

const char *mp_name(void);
bool mp_name_edit(void);        /* true: it was changed */

#endif /* MP_NAME_H */
