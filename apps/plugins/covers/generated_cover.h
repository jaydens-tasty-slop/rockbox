/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The cover of an album without a picture: a colour that comes from its name,
 * and its initials. The same album always gets the same one. */
#ifndef COVERS_GENERATED_COVER_H
#define COVERS_GENERATED_COVER_H

#include "block_picture.h"

/* `letters`: one or two; none makes a note. `seed` picks the colour. */
void generate_cover(struct block *blocks, int side, const char *letters,
                    uint32_t seed);

#endif
