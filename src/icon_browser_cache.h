#ifndef WM_ICON_BROWSER_CACHE_H
#define WM_ICON_BROWSER_CACHE_H

#include "icon_catalog.h"
#include <WINGs/WINGs.h>

typedef struct WIconBrowserIndex WIconBrowserIndex;

void wIconBrowserSchedulePreload(void);
WIconBrowserIndex *wIconBrowserIndexAcquire(void);
void wIconBrowserIndexRelease(WIconBrowserIndex *index);
WIconCatalog *wIconBrowserIndexCatalog(WIconBrowserIndex *index);
int wIconBrowserIndexComplete(WIconBrowserIndex *index);
int wIconBrowserThumbnail(WMScreen *screen, const char *path, int size, int load, WMPixmap **pixmap);

#endif
