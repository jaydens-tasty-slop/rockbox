/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef IMAGEVIEWER_SETTINGS_H
#define IMAGEVIEWER_SETTINGS_H

#include "plugin.h"

struct viewer_settings
{
    int slideshow_seconds;
    bool captions;              /* a picture's name shows for a moment */
    bool knows_controls;        /* has seen how to use the viewer */
};
extern struct viewer_settings viewer_settings;

void viewer_settings_load(void);
void viewer_settings_save(void);        /* if anything changed */

#endif
