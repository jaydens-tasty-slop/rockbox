/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The names in a path. Needs nothing of the screen. */
#ifndef PLUGIN_UI_PATH_H
#define PLUGIN_UI_PATH_H

#include "plugin.h"

/* What is after the last slash: "/Songs/One.mp3" is "One.mp3" */
const char *path_name(const char *path);
/* The same without its ending, "One"; ".name" stays. Returns title. */
char *path_title(char *title, size_t size, const char *path);
/* ending: ".mp3", in small or large letters */
bool path_ends_with(const char *path, const char *ending);

#endif
