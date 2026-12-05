/* Shared icon chooser for Window Maker and WPrefs, extracted from dialog.c.
 * Copyright (c) 1997-2003 Alfredo K. Kojima
 * Copyright (c) 1998-2003 Dan Pascu
 * Copyright (c) 2014-2023 Window Maker Team
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "wconfig.h"
#include <WINGs/WINGs.h>
#include <X11/keysym.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "desktop_icons.h"
#include "icon_browser_cache.h"
#include "icon_search.h"
#include "icon_chooser.h"

struct IconPanel {

	char *paths;
	int iconSize;
	int useTheme;
	WMColor *white;
	WMColor *black;

	WMWindow *win;

	WMLabel *dirLabel;
	WMLabel *iconLabel;
	WMLabel *categoryLabel;
	WMLabel *statusLabel;

	WMList *dirList;
	WMList *iconList;
	WMIconGrid *iconGrid;
	WMScrollView *categoryScroll;
	WMBox *categoryBox;
	WMArray *categoryButtons;
	WMTextField *searchField;
	WMFont *normalfont;
	WIconBrowserIndex *index;
	WMArray *results;
	WMHashTable *disabledCategories;
	WIconCatalogItem *selected;
	int selectedIndex;
	int selectedValid;
	int tileWidth;
	int tileHeight;
	int thumbSize;
	int lastCount;
	WMHandlerID refreshTimer;
	WMHandlerID filterTimer;
	WMHandlerID thumbnailTimer;
#ifdef HAVE_GIO
	GPtrArray *themeDirectories;
	WMDesktopIcons *themeIcons;
#endif

	WMLabel *fileLabel;
	WMTextField *fileField;

	WMButton *okButton;
	WMButton *cancelButton;
	WMButton *chooseButton;
	char *chosenFile;
	Bool modal;
	short done;
	short result;
};

typedef struct {
	WIconCatalogItem *item;
	char *path;
} IconResult;

typedef struct {
	IconPanel *panel;
	WMButton *button;
} CategoryButton;

static void freeIconResult(void *data)
{
	IconResult *result = data;

	wfree(result->path);
	wfree(result);
}

static WIconSource *selectedIconSource(IconPanel *panel)
{
	WMListItem *item = WMGetListSelectedItem(panel->dirList);

	return item ? item->clientData : NULL;
}

static const char *iconResultPath(IconPanel *panel, IconResult *result)
{
	if (result->path)
		return result->path;
#ifdef HAVE_GIO
	if (!selectedIconSource(panel) && result->item->source->themed && panel->themeIcons) {
		GIcon *icon = g_themed_icon_new(result->item->stem);
		const char *path = wDesktopIconsResolve(panel->themeIcons, icon);

		if (path)
			result->path = wstrdup(path);
		g_object_unref(icon);
	}
#endif
	if (!result->path) {
		const char *directory = result->item->source->path;
		size_t length = strlen(directory) + strlen(result->item->name) + 2;

		result->path = wmalloc(length);
		snprintf(result->path, length, "%s/%s", directory, result->item->name);
	}
	return result->path;
}

static void updateIconStatus(IconPanel *panel)
{
	char status[128];

	if (panel->selected && !panel->selectedValid)
		WMSetLabelText(panel->statusLabel, _("Could not load image file "));
	else {
		snprintf(status, sizeof(status), wIconBrowserIndexComplete(panel->index)
			 ? _("Icons: %d") : _("Searching folders... %d icons"),
			 WMGetArrayItemCount(panel->results));
		WMSetLabelText(panel->statusLabel, status);
	}
}

static void thumbnailStep(void *data);
static void selectIcon(IconPanel *panel, int index);

static void scheduleThumbnails(IconPanel *panel)
{
	if (!panel->thumbnailTimer)
		panel->thumbnailTimer = WMAddTimerHandler(1, thumbnailStep, panel);
}

static void refreshIconRows(IconPanel *panel)
{
	int count = WMGetArrayItemCount(panel->results);

	WMSetIconGridItems(panel->iconGrid, count, panel->selectedIndex);
	scheduleThumbnails(panel);
}

static void filterIcons(IconPanel *panel)
{
	char *query = WMGetTextFieldText(panel->searchField);
	WMArray *matches = wIconCatalogFilter(wIconBrowserIndexCatalog(panel->index),
					      selectedIconSource(panel), query, panel->disabledCategories);
	WMArray *results = WMCreateArrayWithDestructor(256, freeIconResult);
	int selected = -1;

	wfree(query);
	for (int i = 0; i < WMGetArrayItemCount(matches); i++) {
		WIconCatalogItem *item = WMGetFromArray(matches, i);
		IconResult *result = wmalloc(sizeof(*result));

		result->item = item;
		WMAddToArray(results, result);
		if (item == panel->selected)
			selected = i;
	}
	WMFreeArray(matches);
	if (panel->results)
		WMFreeArray(panel->results);
	panel->results = results;
	panel->selectedIndex = selected;
	if (selected < 0) {
		panel->selected = NULL;
		WMSetButtonEnabled(panel->okButton, False);
		WMSetTextFieldText(panel->fileField, "");
	}
	updateIconStatus(panel);
	refreshIconRows(panel);
}

static void refreshTimer(void *data)
{
	IconPanel *panel = data;
	int count = wIconCatalogCount(wIconBrowserIndexCatalog(panel->index));

	panel->refreshTimer = NULL;
	if (count != panel->lastCount || wIconBrowserIndexComplete(panel->index)) {
		panel->lastCount = count;
		filterIcons(panel);
	}
	if (!wIconBrowserIndexComplete(panel->index))
		panel->refreshTimer = WMAddTimerHandler(250, refreshTimer, panel);
}

static void filterTimer(void *data)
{
	IconPanel *panel = data;

	panel->filterTimer = NULL;
	filterIcons(panel);
}

static void searchChanged(void *data, WMNotification *notification)
{
	IconPanel *panel = data;

	(void)notification;
	panel->selected = NULL;
	panel->selectedIndex = -1;
	WMSetButtonEnabled(panel->okButton, False);
	if (panel->filterTimer)
		WMDeleteTimerHandler(panel->filterTimer);
	panel->filterTimer = WMAddTimerHandler(120, filterTimer, panel);
}

static void searchKeyEvent(XEvent *event, void *data)
{
	IconPanel *panel = data;
	KeySym key = XLookupKeysym(&event->xkey, 0);

	if (key == XK_Escape)
		WMPerformButtonClick(panel->cancelButton);
	else if ((key == XK_Return || key == XK_KP_Enter) && panel->selected)
		WMPerformButtonClick(panel->okButton);
	else if (key == XK_Down && WMGetArrayItemCount(panel->results)) {
		selectIcon(panel, 0);
		WMSetFocusToWidget(panel->iconList);
	}
}

static void focusSearch(XEvent *event, void *data)
{
	IconPanel *panel = data;

	if (event->type == ButtonPress)
		WMSetFocusToWidget(panel->searchField);
}

static void cancelKeyEvent(XEvent *event, void *data)
{
	IconPanel *panel = data;

	if (event->type == KeyPress && XLookupKeysym(&event->xkey, 0) == XK_Escape)
		WMPerformButtonClick(panel->cancelButton);
}

static const char *categoryLabel(const char *category)
{
	static const struct {
		const char *name;
		const char *label;
	} labels[] = {
		{ "Actions", N_("Actions") },
		{ "Applications", N_("Applications") },
		{ "Categories", N_("Categories") },
		{ "Devices", N_("Devices") },
		{ "Emblems", N_("Emblems") },
		{ "MimeTypes", N_("File types") },
		{ "Places", N_("Places") },
		{ "Status", N_("Status") },
		{ "Other", N_("Other") }
	};

	for (unsigned int i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
		if (!strcmp(category, labels[i].name))
			return _(labels[i].label);
	return category;
}

static void listCallback(void *self, void *data)
{
	IconPanel *panel = data;

	(void)self;
	panel->selected = NULL;
	panel->selectedIndex = -1;
	filterIcons(panel);
}

static void categoryChanged(void *self, void *data)
{
	IconPanel *panel = data;
	WMButton *button = self;
	const char *category = WMGetHangedData(button);

	if (WMGetButtonSelected(button))
		WMHashRemove(panel->disabledCategories, category);
	else
		WMHashInsert(panel->disabledCategories, category, button);
	listCallback(self, data);
}

static void categoryResized(void *data, WMNotification *notification)
{
	IconPanel *panel = data;
	WMRect visible = WMGetScrollViewVisibleRect(panel->categoryScroll);
	WMSize minimum = WMGetBoxMinimumSize(panel->categoryBox);

	(void)notification;
	WMResizeWidget(panel->categoryBox, WMAX(1, visible.size.width),
		       WMAX(visible.size.height, minimum.height));
}

static void scrollCategories(IconPanel *panel, int top)
{
	WMRect visible = WMGetScrollViewVisibleRect(panel->categoryScroll);
	int maxTop = WMAX(0, (int)WMWidgetHeight(panel->categoryBox) - (int)visible.size.height);

	top = WMAX(0, WMIN(maxTop, top));
	if (top != visible.pos.y)
		WMScrollViewScrollPoint(panel->categoryScroll, wmkpoint(0, top));
}

static void categoryEvent(XEvent *event, void *data)
{
	CategoryButton *entry = data;
	IconPanel *panel = entry->panel;
	WMButton *button = entry->button;
	WMRect visible = WMGetScrollViewVisibleRect(panel->categoryScroll);
	int top = visible.pos.y;

	for (int i = 0; i < WMGetArrayItemCount(panel->categoryButtons); i++) {
		CategoryButton *candidate = WMGetFromArray(panel->categoryButtons, i);

		if (candidate == entry) {
			if (event->type == KeyPress) {
				KeySym key = XLookupKeysym(&event->xkey, 0);
				int next = key == XK_Down ? i + 1 : key == XK_Up ? i - 1 : i;

				if (key == XK_Escape)
					WMPerformButtonClick(panel->cancelButton);
				if (next != i && next >= 0 && next < WMGetArrayItemCount(panel->categoryButtons)) {
					CategoryButton *target = WMGetFromArray(panel->categoryButtons, next);

					button = target->button;
					WMSetFocusToWidget(button);
				}
			}
			break;
		}
	}
	if (button && (event->type == FocusIn || event->type == KeyPress)) {
		int y = WMGetViewPosition(WMWidgetView(button)).y;

		if (y < top)
			top = y;
		else if (y + (int)WMWidgetHeight(button) > top + (int)visible.size.height)
			top = y + WMWidgetHeight(button) - visible.size.height;
	} else if (event->type == ButtonPress &&
		   (event->xbutton.button == Button4 || event->xbutton.button == Button5)) {
		top += (event->xbutton.button == Button4 ? -1 : 1) * WMAX(1, (int)visible.size.height / 3);
	}
	scrollCategories(panel, top);
}

static void categoryScrollEvent(XEvent *event, void *data)
{
	IconPanel *panel = data;
	WMRect visible = WMGetScrollViewVisibleRect(panel->categoryScroll);

	if (event->xbutton.button == Button4 || event->xbutton.button == Button5)
		scrollCategories(panel, visible.pos.y + (event->xbutton.button == Button4 ? -1 : 1) *
				 WMAX(1, (int)visible.size.height / 3));
}

static void listIconPaths(IconPanel *panel)
{
	WMArray *sources = wIconCatalogSources(wIconBrowserIndexCatalog(panel->index));
	WMHashTable *categories = WMCreateHashTable(WMStringHashCallbacks);
	WMListItem *item;

	item = WMAddListItem(panel->dirList, _("All icon sources"));
	item->clientData = NULL;
#ifdef HAVE_GIO
	panel->themeDirectories = g_ptr_array_new_with_free_func(g_free);
#endif
	for (int i = 0; i < WMGetArrayItemCount(sources); i++) {
		WIconSource *source = WMGetFromArray(sources, i);
		WMButton *button;
		CategoryButton *entry;

		if (source->exists && access(source->path, X_OK) == 0) {
			item = WMAddListItem(panel->dirList, source->path);
			item->clientData = source;
#ifdef HAVE_GIO
			if (source->themed)
				g_ptr_array_add(panel->themeDirectories, g_strdup(source->path));
#endif
		}
		if (WMHashGet(categories, source->category))
			continue;
		WMHashInsert(categories, source->category, source);
		button = WMCreateSwitchButton(panel->categoryBox);
		WMSetButtonText(button, categoryLabel(source->category));
		WMSetButtonSelected(button, True);
		WMHangData(button, source->category);
		WMSetButtonAction(button, categoryChanged, panel);
		entry = wmalloc(sizeof(*entry));
		entry->panel = panel;
		entry->button = button;
		WMCreateEventHandler(WMWidgetView(button), FocusChangeMask | KeyPressMask | ButtonPressMask,
				     categoryEvent, entry);
		WMPackBoxSubview(panel->categoryBox, button, WMGetButtonPreferredSize(button), False, 0);
		WMAddToArray(panel->categoryButtons, entry);
		WMRealizeWidget(button);
	}
	WMFreeHashTable(categories);
	categoryResized(panel, NULL);
	WMMapSubwidgets(panel->categoryBox);
	WMMapWidget(panel->categoryBox);
	WMSelectListItem(panel->dirList, 0);
}

static void selectIcon(IconPanel *panel, int index)
{
	IconResult *result;
	WMPixmap *pixmap;

	if (index < 0 || index >= WMGetArrayItemCount(panel->results))
		return;
	result = WMGetFromArray(panel->results, index);
	panel->selected = result->item;
	panel->selectedIndex = index;
	if (WMGetIconGridSelectedItem(panel->iconGrid) != index)
		WMSelectIconGridItem(panel->iconGrid, index);
	WMSetTextFieldText(panel->fileField, iconResultPath(panel, result));
	wIconBrowserThumbnail(WMWidgetScreen(panel->win), result->path, panel->thumbSize, 1, &pixmap);
	panel->selectedValid = pixmap != NULL;
	WMSetButtonEnabled(panel->okButton, panel->selectedValid);
	updateIconStatus(panel);
}

static void thumbnailStep(void *data)
{
	IconPanel *panel = data;
	int first, last;
	int redraw = 0;

	panel->thumbnailTimer = NULL;
	WMGetIconGridVisibleRange(panel->iconGrid, &first, &last);
	for (int i = first; i < last; i++) {
		IconResult *result = WMGetFromArray(panel->results, i);
		WMPixmap *pixmap;
		int unresolved = !result->path;
		const char *path = iconResultPath(panel, result);

		if (!wIconBrowserThumbnail(WMWidgetScreen(panel->win), path, panel->thumbSize, 0, &pixmap)) {
			wIconBrowserThumbnail(WMWidgetScreen(panel->win), path, panel->thumbSize, 1, &pixmap);
			WMRedisplayWidget(panel->iconList);
			scheduleThumbnails(panel);
			return;
		}
		redraw |= unresolved;
	}
	if (redraw)
		WMRedisplayWidget(panel->iconList);
}

static void drawIconProc(WMIconGrid *grid, int index, Drawable d, WMRect *rect, Bool selected, void *data)
{
	IconPanel *panel = data;
	WMScreen *screen = WMWidgetScreen(panel->win);
	IconResult *result = WMGetFromArray(panel->results, index);
	WMPixmap *pixmap = NULL;
	const char *name;
	int x = rect->pos.x, width = rect->size.width, length, textWidth;

	(void)grid;
	if (selected)
		XFillRectangle(WMScreenDisplay(screen), d, WMColorGC(panel->white), x, 0, width, rect->size.height);
	if (!result->path || !wIconBrowserThumbnail(screen, result->path, panel->thumbSize, 0, &pixmap))
		scheduleThumbnails(panel);
	if (pixmap) {
		WMSize size = WMGetPixmapSize(pixmap);

		WMDrawPixmap(pixmap, d, x + (width - size.width) / 2,
			     (panel->thumbSize - size.height) / 2 + 3);
	}
	name = result->item->source->themed ? result->item->stem : result->item->name;
	length = strlen(name);
	while (length > 0 && WMWidthOfString(panel->normalfont, name, length) > width - 8) {
		do
			length--;
		while (length > 0 && ((unsigned char)name[length] & 0xc0) == 0x80);
	}
	textWidth = WMWidthOfString(panel->normalfont, name, length);
	WMDrawString(screen, d, panel->black, panel->normalfont,
		     x + (width - textWidth) / 2, panel->thumbSize + 6, name, length);
}

static void iconGridSelected(WMIconGrid *grid, int index, void *data)
{
	IconPanel *panel = data;

	(void)grid;
	selectIcon(panel, index);
}

static int findIconPrefix(WMIconGrid *grid, const char *prefix, void *data)
{
	IconPanel *panel = data;
	char *folded = wIconCatalogFoldName(prefix);
	size_t length = strlen(folded);
	int match = -1;

	(void)grid;
	for (int i = 0; i < WMGetArrayItemCount(panel->results); i++) {
		IconResult *result = WMGetFromArray(panel->results, i);

		if (!strncmp(result->item->searchName, folded, length)) {
			match = i;
			break;
		}
	}
	wfree(folded);
	return match;
}

static void iconListEvent(XEvent *event, void *data)
{
	IconPanel *panel = data;
	KeySym key = XLookupKeysym(&event->xkey, 0);

	if (key == XK_Escape)
		WMPerformButtonClick(panel->cancelButton);
	else if ((key == XK_Return || key == XK_KP_Enter) && panel->selected)
		WMPerformButtonClick(panel->okButton);
}

static void buttonCallback(void *self, void *data)
{
	IconPanel *panel = data;

	if (self == panel->chooseButton) {
		WMFilePanel *filePanel = WMGetOpenPanel(WMWidgetScreen(panel->win));

		WMSetFilePanelCanChooseFiles(filePanel, True);
		WMSetFilePanelCanChooseDirectories(filePanel, False);
		if (!WMRunModalFilePanelForDirectory(filePanel, panel->win, "/", _("Select Icon"), NULL))
			return;
		panel->chosenFile = WMGetFilePanelFileName(filePanel);
		if (!panel->chosenFile)
			return;
		panel->done = True;
		panel->result = True;
	} else if (self == panel->okButton && panel->selected && panel->selectedValid) {
		panel->done = True;
		panel->result = True;
	} else if (self == panel->cancelButton || self == panel->win) {
		panel->done = True;
		panel->result = False;
	}
	if (panel->done && panel->modal)
		WMBreakModalLoop(WMWidgetScreen(panel->win));
}

IconPanel *wIconChooserCreate(WMScreen *screen, WMSize maximum, const char *paths,
			      int iconSize, int useTheme, Bool allowFileBrowse)
{
	IconPanel *panel;
	WMColor *color;
	WMFont *boldFont;
	int wmScaleWidth, wmScaleHeight;
	int padding, spacing, em, listWidth, fontHeight;
	WMBox *column, *columns, *directories, *icons, *fileRow, *buttons, *searchRow;
	WMLabel *searchLabel;
	WMSize size, buttonSize, cancelSize;

	panel = wmalloc(sizeof(IconPanel));

	panel->paths = wstrdup(paths ? paths : "");
	panel->iconSize = iconSize;
	panel->useTheme = useTheme;
	panel->index = wIconBrowserIndexAcquire(paths, iconSize, useTheme);
	panel->disabledCategories = WMCreateHashTable(WMStringHashCallbacks);
	panel->categoryButtons = WMCreateArrayWithDestructor(8, wfree);
	panel->selectedIndex = -1;
	panel->lastCount = -1;
#ifdef HAVE_GIO
	if (useTheme)
		panel->themeIcons = wDesktopIconsCreate(NULL, iconSize, NULL, NULL);
#endif

	panel->white = WMWhiteColor(screen);
	panel->black = WMBlackColor(screen);
	panel->win = WMCreateWindow(screen, "iconChooser");
	WMGetScaleBaseFromSystemFont(screen, &wmScaleWidth, &wmScaleHeight);
	padding = WMAX(WMScaleY(10), 1);
	spacing = WMAX(WMScaleY(5), 1);
	column = WMCreateBox(panel->win);
	WMSetBoxBorderWidth(column, padding);
	searchRow = WMCreateBox(column);
	WMSetBoxHorizontal(searchRow, True);
	searchLabel = WMCreateLabel(searchRow);
	WMSetLabelText(searchLabel, _("Search:"));
	WMPackBoxSubview(searchRow, searchLabel, WMGetLabelPreferredSize(searchLabel), False, spacing);
	panel->searchField = WMCreateTextField(searchRow);
	WMPackBoxSubview(searchRow, panel->searchField, WMGetTextFieldPreferredSize(panel->searchField, 30), True, 0);
	WMPackBoxSubview(column, searchRow, WMGetBoxMinimumSize(searchRow), False, padding);
	WMMapSubwidgets(searchRow);
	columns = WMCreateBox(column);
	WMSetBoxHorizontal(columns, True);
	directories = WMCreateBox(columns);
	icons = WMCreateBox(columns);

	boldFont = WMDefaultBoldSystemFont(screen);
	panel->normalfont = WMDefaultSystemFont(screen);
	em = WMWidthOfString(panel->normalfont, "M", 1);
	fontHeight = WMFontHeight(panel->normalfont);
	panel->thumbSize = WMAX(32, fontHeight * 3);
	panel->tileWidth = WMAX(panel->thumbSize + 12, 9 * em);
	panel->tileHeight = panel->thumbSize + fontHeight + 12;

	panel->dirLabel = WMCreateLabel(directories);
	WMSetLabelText(panel->dirLabel, _("Directories"));
	WMSetLabelFont(panel->dirLabel, boldFont);
	WMSetLabelTextAlignment(panel->dirLabel, WACenter);

	WMSetLabelRelief(panel->dirLabel, WRSunken);

	panel->iconLabel = WMCreateLabel(icons);
	WMSetLabelText(panel->iconLabel, _("Icons"));
	WMSetLabelFont(panel->iconLabel, boldFont);
	WMSetLabelTextAlignment(panel->iconLabel, WACenter);

	WMReleaseFont(boldFont);

	color = WMWhiteColor(screen);
	WMSetLabelTextColor(panel->dirLabel, color);
	WMSetLabelTextColor(panel->iconLabel, color);
	WMReleaseColor(color);

	color = WMDarkGrayColor(screen);
	WMSetWidgetBackgroundColor(panel->iconLabel, color);
	WMSetWidgetBackgroundColor(panel->dirLabel, color);
	WMReleaseColor(color);

	WMSetLabelRelief(panel->iconLabel, WRSunken);

	size = WMGetLabelPreferredSize(panel->dirLabel);
	cancelSize = WMGetLabelPreferredSize(panel->iconLabel);
	size.height = cancelSize.height = WMAX(size.height, cancelSize.height);
	WMPackBoxSubview(directories, panel->dirLabel, size, False, spacing);
	WMPackBoxSubview(icons, panel->iconLabel, cancelSize, False, spacing);

	panel->dirList = WMCreateList(directories);
	WMSetListAction(panel->dirList, listCallback, panel);
	panel->categoryLabel = WMCreateLabel(directories);
	WMSetLabelText(panel->categoryLabel, _("Categories"));
	panel->categoryScroll = WMCreateScrollView(directories);
	WMSetScrollViewRelief(panel->categoryScroll, WRSunken);
	WMSetScrollViewHasVerticalScroller(panel->categoryScroll, True);
	panel->categoryBox = WMCreateBox(directories);
	WMSetScrollViewContentView(panel->categoryScroll, WMWidgetView(panel->categoryBox));
	WMSetViewNotifySizeChanges(WMWidgetView(panel->categoryScroll), True);
	WMAddNotificationObserver(categoryResized, panel, WMViewSizeDidChangeNotification,
				  WMWidgetView(panel->categoryScroll));
	WMCreateEventHandler(WMWidgetView(panel->categoryBox), ButtonPressMask, categoryScrollEvent, panel);
	panel->iconGrid = WMCreateIconGrid(icons, panel->tileWidth, panel->tileHeight,
					   drawIconProc, iconGridSelected, panel);
	WMSetIconGridFindProc(panel->iconGrid, findIconPrefix);
	panel->iconList = WMGetIconGridList(panel->iconGrid);
	WMCreateEventHandler(WMWidgetView(panel->iconList), KeyPressMask, iconListEvent, panel);
	WMCreateEventHandler(WMWidgetView(panel->searchField), KeyPressMask, searchKeyEvent, panel);
	WMCreateEventHandler(WMWidgetView(panel->searchField), ButtonPressMask, focusSearch, panel);
	WMCreateEventHandler(WMWidgetView(panel->dirList), KeyPressMask, cancelKeyEvent, panel);

	listWidth = WMAX(0, (int)maximum.width - 3 * padding);
	WMPackBoxSubview(directories, panel->dirList,
			 wmksize(WMAX(12 * em, WMIN(24 * em, listWidth * 24 / 66)),
				 6 * WMGetListItemHeight(panel->dirList) + 4), True, spacing);
	WMPackBoxSubview(directories, panel->categoryLabel,
			 WMGetLabelPreferredSize(panel->categoryLabel), False, spacing);
	WMPackBoxSubview(directories, panel->categoryScroll,
			 wmksize(12 * em, 6 * (fontHeight + 4) + 4), True, 0);
	WMPackBoxSubview(icons, panel->iconList,
			 wmksize(WMAX(2 * panel->tileWidth, WMIN(42 * em, listWidth * 42 / 66)),
				 4 * panel->tileHeight + 4), True, spacing);
	panel->statusLabel = WMCreateLabel(icons);
	WMPackBoxSubview(icons, panel->statusLabel, wmksize(12 * em, fontHeight + 6), False, 0);
	WMPackBoxSubview(columns, directories, WMGetBoxMinimumSize(directories), True, padding);
	WMPackBoxSubview(columns, icons, WMGetBoxMinimumSize(icons), True, 0);
	WMPackBoxSubview(column, columns, WMGetBoxMinimumSize(columns), False, padding);
	WMMapSubwidgets(directories);
	WMMapSubwidgets(icons);
	WMMapSubwidgets(columns);

	fileRow = WMCreateBox(column);
	WMSetBoxHorizontal(fileRow, True);
	panel->fileLabel = WMCreateLabel(fileRow);
	WMSetLabelText(panel->fileLabel, _("File Name:"));
	WMPackBoxSubview(fileRow, panel->fileLabel, WMGetLabelPreferredSize(panel->fileLabel), False, spacing);

	panel->fileField = WMCreateTextField(fileRow);
	WMSetViewNextResponder(WMWidgetView(panel->fileField), WMWidgetView(panel->win));
	WMSetTextFieldEditable(panel->fileField, False);
	WMPackBoxSubview(fileRow, panel->fileField, WMGetTextFieldPreferredSize(panel->fileField, 28), True, 0);
	WMPackBoxSubview(column, fileRow, WMGetBoxMinimumSize(fileRow), False, padding);
	WMMapSubwidgets(fileRow);

	buttons = WMCreateBox(column);
	WMSetBoxHorizontal(buttons, True);
	panel->okButton = WMCreateCommandButton(buttons);
	WMSetButtonText(panel->okButton, _("OK"));
	WMSetButtonEnabled(panel->okButton, False);
	WMSetButtonAction(panel->okButton, buttonCallback, panel);

	panel->cancelButton = WMCreateCommandButton(buttons);
	WMSetButtonText(panel->cancelButton, _("Cancel"));
	WMSetButtonAction(panel->cancelButton, buttonCallback, panel);
	buttonSize = WMGetButtonPreferredSize(panel->okButton);
	cancelSize = WMGetButtonPreferredSize(panel->cancelButton);
	buttonSize.width = WMAX(WMScaleX(80), WMAX(buttonSize.width, cancelSize.width));
	buttonSize.height = WMAX(buttonSize.height, cancelSize.height);
	WMResizeWidget(panel->okButton, buttonSize.width, buttonSize.height);
	WMResizeWidget(panel->cancelButton, buttonSize.width, buttonSize.height);
	WMAddBoxSubviewAtEnd(buttons, WMWidgetView(panel->okButton), False, True, buttonSize.width, 0, 0);
	WMAddBoxSubviewAtEnd(buttons, WMWidgetView(panel->cancelButton), False, True, buttonSize.width, 0, spacing);
	if (allowFileBrowse) {
		panel->chooseButton = WMCreateCommandButton(buttons);
		WMSetButtonText(panel->chooseButton, _("Browse..."));
		WMSetButtonAction(panel->chooseButton, buttonCallback, panel);
		WMPackBoxSubview(buttons, panel->chooseButton, WMGetButtonPreferredSize(panel->chooseButton), False, 0);
	}
	WMPackBoxSubview(column, buttons, WMGetBoxMinimumSize(buttons), False, 0);
	WMMapSubwidgets(buttons);
	size = WMGetBoxMinimumSize(column);
	WMResizeWidget(column, size.width, size.height);
	WMResizeWindowToFitContent(panel->win, column, maximum);
	WMRealizeWidget(panel->win);
	WMMapSubwidgets(panel->win);
	WMMapSubwidgets(column);

	/* put icon paths in the list */
	listIconPaths(panel);
	WMAddNotificationObserver(searchChanged, panel, WMTextDidChangeNotification, panel->searchField);
	filterIcons(panel);
	panel->refreshTimer = WMAddTimerHandler(250, refreshTimer, panel);

	return panel;
}

WMWindow *wIconChooserWindow(IconPanel *panel)
{
	return panel->win;
}

Bool wIconChooserDone(IconPanel *panel)
{
	return panel->done;
}

void wIconChooserFocus(IconPanel *panel)
{
	WMSetFocusToWidget(panel->searchField);
}

Bool wIconChooserRunModal(IconPanel *panel, WMWindow *owner, char **file)
{
	WMScreen *screen = WMWidgetScreen(panel->win);
	Bool result;

	WMSetWindowTitle(panel->win, _("Icon Chooser"));
	WMSetWindowCloseAction(panel->win, buttonCallback, panel);
	WMChangePanelOwner(panel->win, owner);
	WMMapWidget(panel->win);
	wIconChooserFocus(panel);
	panel->modal = True;
	WMRunModalLoop(screen, WMWidgetView(panel->win));
	panel->modal = False;
	result = wIconChooserSelection(panel, file);
	WMCloseWindow(panel->win);
	return result;
}

Bool wIconChooserSelection(IconPanel *panel, char **file)
{
	if (panel->result && panel->chosenFile) {
		*file = wstrdup(panel->chosenFile);
	} else if (panel->result) {
		char *defaultPath, *wantedPath, *selectedName = NULL;
		const char *name = panel->selected->name;

		wantedPath = WMGetTextFieldText(panel->fileField);
#ifdef HAVE_GIO
		if (panel->selected->source->themed)
			selectedName = wThemeIconName(panel->themeDirectories,
						      panel->selected->source->path, name,
						      panel->paths, panel->iconSize);
#endif
		if (selectedName)
			*file = selectedName;
		else if ((defaultPath = wFindIcon(panel->paths, name, panel->iconSize, panel->useTheme))) {
			*file = wstrdup(strcmp(wantedPath, defaultPath) ? wantedPath : name);
			wfree(defaultPath);
		} else
			*file = wstrdup(wantedPath);
		wfree(wantedPath);
	} else {
		*file = NULL;
	}

	return panel->result;
}

void wIconChooserDestroy(IconPanel *panel)
{
	if (panel->refreshTimer)
		WMDeleteTimerHandler(panel->refreshTimer);
	if (panel->filterTimer)
		WMDeleteTimerHandler(panel->filterTimer);
	if (panel->thumbnailTimer)
		WMDeleteTimerHandler(panel->thumbnailTimer);
	WMRemoveNotificationObserver(panel);
	if (panel->results)
		WMFreeArray(panel->results);
	WMFreeHashTable(panel->disabledCategories);
	wIconBrowserIndexRelease(panel->index);
	WMReleaseFont(panel->normalfont);
#ifdef HAVE_GIO
	if (panel->themeDirectories)
		g_ptr_array_unref(panel->themeDirectories);
	if (panel->themeIcons)
		wDesktopIconsDestroy(panel->themeIcons);
#endif


	WMDestroyWidget(panel->win);
	WMReleaseColor(panel->white);
	WMReleaseColor(panel->black);
	wfree(panel->paths);
	wfree(panel->chosenFile);
	WMFreeArray(panel->categoryButtons);

	wfree(panel);
}
