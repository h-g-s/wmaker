#ifndef WM_ICON_CHOOSER_H
#define WM_ICON_CHOOSER_H

#include <WINGs/WINGs.h>

typedef struct IconPanel IconPanel;

IconPanel *wIconChooserCreate(WMScreen *screen, WMSize maximum, const char *paths,
			      int iconSize, int useTheme, Bool allowFileBrowse);
WMWindow *wIconChooserWindow(IconPanel *panel);
void wIconChooserFocus(IconPanel *panel);
Bool wIconChooserDone(IconPanel *panel);
Bool wIconChooserRunModal(IconPanel *panel, WMWindow *owner, char **file);
Bool wIconChooserSelection(IconPanel *panel, char **file);
void wIconChooserDestroy(IconPanel *panel);

#endif
