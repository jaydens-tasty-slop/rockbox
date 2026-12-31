 /***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Port of xrick, a Rick Dangerous clone, to Rockbox.
 * See http://www.bigorno.net/xrick/
 *
 * Copyright (C) 2008-2014 Pierluigi Vicinanza
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

#include "xrick/system/system.h"
#include "xrick/game.h"

#include "plugin.h"
#include "lib/gamepad_game.h"
#ifdef HAVE_MISSING_FILES_SCREEN
#include "lib/text_screen.h"
#endif

/* Plug-in entry point */
enum plugin_status plugin_start(const void* parameter)
{
    char *filename = (char*)parameter;
#ifdef HAVE_MISSING_FILES_SCREEN
    /* before sys_init(), which stops the music */
    if (!filename && !rb->file_exists(ROCKBOX_DIR "/xrick/filelist.dat"))
    {
        return text_screen("xrick needs its game files: filelist.dat and all "
                           "the files that come with it.\n\nCopy them to "
                           ROCKBOX_DIR "/xrick on the card." MISSING_FILES_END)
               ? PLUGIN_USB_CONNECTED : PLUGIN_OK;
    }
#endif
    bool success = sys_init(1, &filename);
    if (success)
    {
        game_run();
    }
    sys_shutdown();
    return (success? PLUGIN_OK : PLUGIN_ERROR);
}

/* eof */
