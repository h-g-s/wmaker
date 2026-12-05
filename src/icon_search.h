#ifndef WM_ICON_SEARCH_H
#define WM_ICON_SEARCH_H

#include "wconfig.h"

char *wFindIcon(const char *paths, const char *file, int size, int useTheme);

#ifdef HAVE_GIO
#include <glib.h>
char *wThemeIconName(GPtrArray *directories, const char *directory, const char *file,
		     const char *paths, int size);
#endif

#endif
