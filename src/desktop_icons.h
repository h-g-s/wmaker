#ifndef WM_DESKTOP_ICONS_H
#define WM_DESKTOP_ICONS_H

#include "wconfig.h"

#ifdef HAVE_GIO
#include <gio/gio.h>

typedef struct WMDesktopIcons WMDesktopIcons;
typedef void (*WMDesktopIconWatch)(void *data, const char *path);

typedef struct {
	char *path;
	char *context;
} WMDesktopIconDirectory;

gboolean wDesktopIconThemeValid(const char *name);
char *wDesktopIconTheme(void);
GPtrArray *wDesktopIconThemes(void);
WMDesktopIcons *wDesktopIconsCreate(const char *theme, int size, WMDesktopIconWatch watch, void *data);
const char *wDesktopIconsResolve(WMDesktopIcons *icons, GIcon *icon);
GPtrArray *wDesktopIconsDirectories(WMDesktopIcons *icons);
GPtrArray *wDesktopIconsDirectoryInfo(WMDesktopIcons *icons);
GPtrArray *wDesktopIconsFallbackDirectories(WMDesktopIcons *icons);
void wDesktopIconsDestroy(WMDesktopIcons *icons);

#endif
#endif
