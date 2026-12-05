#ifndef WPREFS_ICON_THEME_H
#define WPREFS_ICON_THEME_H

#include "wconfig.h"

#ifdef HAVE_GIO
#include <gio/gio.h>

gboolean WPrefsSaveGTKIconTheme(const char *name, GError **error);
#endif

#endif
