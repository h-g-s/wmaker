/* dialog.c - dialog windows for internal use
 *
 *  Window Maker window manager
 *
 *  Copyright (c) 1997-2003 Alfredo K. Kojima
 *  Copyright (c) 1998-2003 Dan Pascu
 *  Copyright (c) 2014-2023 Window Maker Team
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along
 *  with this program; if not, see <https://www.gnu.org/licenses/>.
 */

#include "wconfig.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <limits.h>
#include <errno.h>
#include <time.h>
#include <sys/utsname.h>

#ifdef HAVE_MALLOC_H
#include <malloc.h>
#endif

#include <signal.h>
#ifdef __FreeBSD__
#include <sys/signal.h>
#endif

#ifndef PATH_MAX
#define PATH_MAX DEFAULT_PATH_MAX
#endif

#include "WindowMaker.h"
#include "GNUstep.h"
#include "screen.h"
#include "window.h"
#include "dialog.h"
#include "misc.h"
#include "stacking.h"
#include "framewin.h"
#include "window.h"
#include "actions.h"
#include "xinerama.h"
#include "desktop_icons.h"
#include "icon_browser_cache.h"


static WMPoint getCenter(WScreen * scr, int width, int height)
{
	return wGetPointToCenterRectInHead(scr, wGetHeadForPointerLocation(scr), width, height);
}

WMSize wGetDialogMaximumSize(WScreen *scr, int margin)
{
	WMRect rect = wGetRectForHead(scr, wGetHeadForPointerLocation(scr));
	int titleHeight = WMFontHeight(scr->title_font) +
		2 * (wPreferences.window_title_clearance + TITLEBAR_EXTEND_SPACE);

	titleHeight = WMAX(wPreferences.window_title_min_height,
			   WMIN(titleHeight, wPreferences.window_title_max_height));
	return wmksize(WMAX(64, (int)rect.size.width - 2 * (margin + scr->frame_border_width)),
		       WMAX(64, (int)rect.size.height - titleHeight - 2 * (margin + scr->frame_border_width)));
}

int wMessageDialog(WScreen *scr, const char *title, const char *message, const char *defBtn, const char *altBtn, const char *othBtn)
{
	WMAlertPanel *panel;
	Window parent;
	WWindow *wwin;
	int result;
	WMPoint center;
	int pwidth, pheight;

	panel = WMCreateScaledAlertPanel(scr->wmscreen, NULL, title, message, defBtn, altBtn, othBtn);
	pwidth = WMWidgetWidth(panel->win);
	pheight = WMWidgetHeight(panel->win);

	parent = XCreateSimpleWindow(dpy, scr->root_win, 0, 0, pwidth, pheight, 0, 0, 0);

	XReparentWindow(dpy, WMWidgetXID(panel->win), parent, 0, 0);

	center = getCenter(scr, pwidth, pheight);
	wwin = wManageInternalWindow(scr, parent, None, NULL, center.x, center.y, pwidth, pheight);
	wwin->client_leader = WMWidgetXID(panel->win);

	WMMapWidget(panel->win);

	wWindowMap(wwin);

	WMRunModalLoop(WMWidgetScreen(panel->win), WMWidgetView(panel->win));

	result = panel->result;

	WMUnmapWidget(panel->win);

	wUnmanageWindow(wwin, False, False);

	WMDestroyAlertPanel(panel);

	XDestroyWindow(dpy, parent);

	return result;
}

static void toggleSaveSession(WMWidget *w, void *data)
{
	/* Parameter not used, but tell the compiler that it is ok */
	(void) data;

	wPreferences.save_session_on_exit = WMGetButtonSelected((WMButton *) w);
}

int wExitDialog(WScreen *scr, const char *title, const char *message, const char *defBtn, const char *altBtn, const char *othBtn)
{
	WMAlertPanel *panel;
	WMButton *saveSessionBtn;
	Window parent;
	WWindow *wwin;
	WMPoint center;
	int result;
	int pwidth, pheight;

	panel = WMCreateScaledAlertPanel(scr->wmscreen, NULL, title, message, defBtn, altBtn, othBtn);
	pwidth = WMWidgetWidth(panel->win);
	pheight = WMWidgetHeight(panel->win);

	/* add save session button */
	saveSessionBtn = WMCreateSwitchButton(panel->hbox);
	WMSetButtonAction(saveSessionBtn, toggleSaveSession, NULL);
	WMAddBoxSubview(panel->hbox, WMWidgetView(saveSessionBtn), False, True, pwidth / 2, 0, 0);
	WMSetButtonText(saveSessionBtn, _("Save workspace state"));
	WMSetButtonSelected(saveSessionBtn, wPreferences.save_session_on_exit);
	WMRealizeWidget(saveSessionBtn);
	WMMapWidget(saveSessionBtn);

	parent = XCreateSimpleWindow(dpy, scr->root_win, 0, 0, pwidth, pheight, 0, 0, 0);

	XReparentWindow(dpy, WMWidgetXID(panel->win), parent, 0, 0);

	center = getCenter(scr, pwidth, pheight);
	wwin = wManageInternalWindow(scr, parent, None, NULL, center.x, center.y, pwidth, pheight);

	wwin->client_leader = WMWidgetXID(panel->win);

	WMMapWidget(panel->win);

	wWindowMap(wwin);

	WMRunModalLoop(WMWidgetScreen(panel->win), WMWidgetView(panel->win));

	result = panel->result;

	WMUnmapWidget(panel->win);

	wUnmanageWindow(wwin, False, False);

	WMDestroyAlertPanel(panel);

	XDestroyWindow(dpy, parent);

	return result;
}

typedef struct _WMInputPanelWithHistory {
	WMInputPanel *panel;
	WMArray *history;
	int histpos;
	char *prefix;
	char *suffix;
	char *rest;
	WMArray *variants;
	int varpos;
} WMInputPanelWithHistory;

static char *HistoryFileName(const char *name)
{
	char *filename = NULL;

	filename = getenv("XDG_STATE_HOME");
	if (filename)
		filename = wstrappend(wexpandpath(filename), "/" PACKAGE_TARNAME "/History");
	else
		filename = wstrconcat(wusergnusteppath(), "/.AppInfo/" PACKAGE_TARNAME "/History");

	if (name && strlen(name)) {
		filename = wstrappend(filename, ".");
		filename = wstrappend(filename, name);
	}
	return filename;
}

static int strmatch(const void *str1, const void *str2)
{
	return !strcmp((const char *)str1, (const char *)str2);
}

static WMArray *LoadHistory(const char *filename, int max)
{
	WMPropList *plhistory;
	WMPropList *plitem;
	WMArray *history;
	int i, num;
	char *str;

	history = WMCreateArrayWithDestructor(1, wfree);
	WMAddToArray(history, wstrdup(""));

	plhistory = WMReadPropListFromFile(filename);

	if (plhistory) {
		if (WMIsPLArray(plhistory)) {
			num = WMGetPropListItemCount(plhistory);

			for (i = 0; i < num; ++i) {
				plitem = WMGetFromPLArray(plhistory, i);
				if (WMIsPLString(plitem)) {
					str = WMGetFromPLString(plitem);
					if (WMFindInArray(history, strmatch, str) == WANotFound) {
						/*
						 * The string here is duplicated because it will be freed
						 * automatically when the array is deleted. This is not really
						 * great because it is already an allocated string,
						 * unfortunately we cannot re-use it because it will be freed
						 * when we discard the PL (and we don't want to waste the PL's
						 * memory either)
						 */
						WMAddToArray(history, wstrdup(str));
						if (--max <= 0)
							break;
					}
				}
			}
		}
		WMReleasePropList(plhistory);
	}

	return history;
}

static void SaveHistory(WMArray * history, const char *filename)
{
	int i;
	WMPropList *plhistory;

	plhistory = WMCreatePLArray(NULL);

	for (i = 0; i < WMGetArrayItemCount(history); ++i)
		WMAddToPLArray(plhistory, WMCreatePLString(WMGetFromArray(history, i)));

	WMWritePropListToFile(plhistory, filename);
	WMReleasePropList(plhistory);
}

static int pstrcmp(const char **str1, const char **str2)
{
	return strcmp(*str1, *str2);
}

static void
ScanFiles(const char *dir, const char *prefix, unsigned acceptmask, unsigned declinemask, WMArray * result)
{
	int prefixlen;
	DIR *d;
	struct dirent *de;
	struct stat sb;
	char *fullfilename, *suffix;

	prefixlen = strlen(prefix);
	d = opendir(dir);
	if (d != NULL) {
		while ((de = readdir(d)) != NULL) {
			if (strlen(de->d_name) > prefixlen &&
			    !strncmp(prefix, de->d_name, prefixlen) &&
			    strcmp(de->d_name, ".") != 0 && strcmp(de->d_name, "..")) {
				fullfilename = wstrconcat((char *)dir, "/");
				fullfilename = wstrappend(fullfilename, de->d_name);

				if (stat(fullfilename, &sb) == 0 &&
				    (sb.st_mode & acceptmask) &&
				    !(sb.st_mode & declinemask) &&
				    WMFindInArray(result, (WMMatchDataProc *) strmatch,
						  de->d_name + prefixlen) == WANotFound) {
					suffix = wstrdup(de->d_name + prefixlen);
					if (sb.st_mode & S_IFDIR)
						suffix = wstrappend(suffix, "/");
					WMAddToArray(result, suffix);
				}
				wfree(fullfilename);
			}
		}
		closedir(d);
	}
}

static WMArray *GenerateVariants(const char *complete)
{
	Bool firstWord = True;
	WMArray *variants = NULL;
	char *pos = NULL, *path = NULL, *tmp = NULL, *dir = NULL, *prefix = NULL;

	variants = WMCreateArrayWithDestructor(0, wfree);

	while (*complete == ' ')
		++complete;

	pos = strrchr(complete, ' ');
	if (pos != NULL) {
		complete = pos + 1;
		firstWord = False;
	}

	pos = strrchr(complete, '/');
	if (pos != NULL) {
		tmp = wstrndup((char *)complete, pos - complete + 1);
		if (*tmp == '~' && *(tmp + 1) == '/' && getenv("HOME")) {
			dir = wstrdup(getenv("HOME"));
			dir = wstrappend(dir, tmp + 1);
			wfree(tmp);
		} else {
			dir = tmp;
		}
		prefix = wstrdup(pos + 1);
		ScanFiles(dir, prefix, (unsigned)-1, 0, variants);
		wfree(dir);
		wfree(prefix);
	} else if (*complete == '~') {
		WMAddToArray(variants, wstrdup("/"));
	} else if (firstWord) {
		path = getenv("PATH");
		while (path) {
			pos = strchr(path, ':');
			if (pos) {
				tmp = wstrndup(path, pos - path);
				path = pos + 1;
			} else if (*path != '\0') {
				tmp = wstrdup(path);
				path = NULL;
			} else
				break;
			ScanFiles(tmp, complete, S_IXOTH | S_IXGRP | S_IXUSR, S_IFDIR, variants);
			wfree(tmp);
		}
	}

	WMSortArray(variants, (WMCompareDataProc *) pstrcmp);
	return variants;
}

static void handleHistoryKeyPress(XEvent * event, void *clientData)
{
	char *text;
	unsigned pos;
	WMInputPanelWithHistory *p = (WMInputPanelWithHistory *) clientData;
	KeySym ksym;

	ksym = XLookupKeysym(&event->xkey, 0);

	switch (ksym) {
	case XK_Up:
		if (p->histpos < WMGetArrayItemCount(p->history) - 1) {
			if (p->histpos == 0)
				wfree(WMReplaceInArray(p->history, 0, WMGetTextFieldText(p->panel->text)));
			p->histpos++;
			WMSetTextFieldText(p->panel->text, WMGetFromArray(p->history, p->histpos));
		}
		break;
	case XK_Down:
		if (p->histpos > 0) {
			p->histpos--;
			WMSetTextFieldText(p->panel->text, WMGetFromArray(p->history, p->histpos));
		}
		break;
	case XK_Tab:
		if (!p->variants) {
			text = WMGetTextFieldText(p->panel->text);
			pos = WMGetTextFieldCursorPosition(p->panel->text);
			p->prefix = wstrndup(text, pos);
			p->suffix = wstrdup(text + pos);
			wfree(text);
			p->variants = GenerateVariants(p->prefix);
			p->varpos = 0;
			if (!p->variants) {
				wfree(p->prefix);
				wfree(p->suffix);
				p->prefix = NULL;
				p->suffix = NULL;
			}
		}
		if (p->variants && p->prefix && p->suffix) {
			p->varpos++;
			if (p->varpos > WMGetArrayItemCount(p->variants))
				p->varpos = 0;
			if (p->varpos > 0)
				text = wstrconcat(p->prefix, WMGetFromArray(p->variants, p->varpos - 1));
			else
				text = wstrdup(p->prefix);
			pos = strlen(text);
			text = wstrappend(text, p->suffix);
			WMSetTextFieldText(p->panel->text, text);
			WMSetTextFieldCursorPosition(p->panel->text, pos);
			wfree(text);
		}
		break;
	}
	if (ksym != XK_Tab) {
		if (p->prefix) {
			wfree(p->prefix);
			p->prefix = NULL;
		}
		if (p->suffix) {
			wfree(p->suffix);
			p->suffix = NULL;
		}
		if (p->variants) {
			WMFreeArray(p->variants);
			p->variants = NULL;
		}
	}
}

int wAdvancedInputDialog(WScreen *scr, const char *title, const char *message, const char *name, char **text)
{
	WWindow *wwin;
	Window parent;
	char *result;
	WMPoint center;
	WMInputPanelWithHistory *p;
	char *filename;
	int pwidth, pheight;

	filename = HistoryFileName(name);
	p = wmalloc(sizeof(WMInputPanelWithHistory));
	p->panel = WMCreateScaledInputPanel(scr->wmscreen, NULL, title, message, *text, _("OK"), _("Cancel"));
	p->history = LoadHistory(filename, wPreferences.history_lines);
	p->histpos = 0;
	p->prefix = NULL;
	p->suffix = NULL;
	p->rest = NULL;
	p->variants = NULL;
	p->varpos = 0;
	WMCreateEventHandler(WMWidgetView(p->panel->text), KeyPressMask, handleHistoryKeyPress, p);
	pwidth = WMWidgetWidth(p->panel->win);
	pheight = WMWidgetHeight(p->panel->win);

	parent = XCreateSimpleWindow(dpy, scr->root_win, 0, 0, pwidth, pheight, 0, 0, 0);
	XSelectInput(dpy, parent, KeyPressMask | KeyReleaseMask);

	XReparentWindow(dpy, WMWidgetXID(p->panel->win), parent, 0, 0);

	center = getCenter(scr, pwidth, pheight);
	wwin = wManageInternalWindow(scr, parent, None, NULL, center.x, center.y, pwidth, pheight);

	wwin->client_leader = WMWidgetXID(p->panel->win);

	WMMapWidget(p->panel->win);

	wWindowMap(wwin);

	WMRunModalLoop(WMWidgetScreen(p->panel->win), WMWidgetView(p->panel->win));

	if (p->panel->result == WAPRDefault) {
		result = WMGetTextFieldText(p->panel->text);
		wfree(WMReplaceInArray(p->history, 0, wstrdup(result)));
		SaveHistory(p->history, filename);
	} else
		result = NULL;

	wUnmanageWindow(wwin, False, False);

	WMDestroyInputPanel(p->panel);
	WMFreeArray(p->history);
	wfree(p);
	wfree(filename);

	XDestroyWindow(dpy, parent);

	if (result == NULL)
		return False;
	else {
		if (*text)
			wfree(*text);
		*text = result;

		return True;
	}
}

int wInputDialog(WScreen *scr, const char *title, const char *message, char **text)
{
	WWindow *wwin;
	Window parent;
	WMInputPanel *panel;
	char *result;
	WMPoint center;
	int pwidth, pheight;

	panel = WMCreateScaledInputPanel(scr->wmscreen, NULL, title, message, *text, _("OK"), _("Cancel"));
	pwidth = WMWidgetWidth(panel->win);
	pheight = WMWidgetHeight(panel->win);

	parent = XCreateSimpleWindow(dpy, scr->root_win, 0, 0, pwidth, pheight, 0, 0, 0);
	XSelectInput(dpy, parent, KeyPressMask | KeyReleaseMask);

	XReparentWindow(dpy, WMWidgetXID(panel->win), parent, 0, 0);

	center = getCenter(scr, pwidth, pheight);
	wwin = wManageInternalWindow(scr, parent, None, NULL, center.x, center.y, pwidth, pheight);

	wwin->client_leader = WMWidgetXID(panel->win);

	WMMapWidget(panel->win);

	wWindowMap(wwin);

	WMRunModalLoop(WMWidgetScreen(panel->win), WMWidgetView(panel->win));

	if (panel->result == WAPRDefault)
		result = WMGetTextFieldText(panel->text);
	else
		result = NULL;

	wUnmanageWindow(wwin, False, False);

	WMDestroyInputPanel(panel);

	XDestroyWindow(dpy, parent);

	if (result == NULL)
		return False;
	else {
		if (*text)
			wfree(*text);
		*text = result;

		return True;
	}
}

/*
 *****************************************************************
 * Icon Selection Panel
 *****************************************************************
 */

typedef struct IconPanel {

	WScreen *scr;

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

	WMLabel *iconView;

	WMLabel *fileLabel;
	WMTextField *fileField;

	WMButton *okButton;
	WMButton *cancelButton;
#if 0
	WMButton *chooseButton;
#endif
	short done;
	short result;
} IconPanel;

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

static void setViewedImage(IconPanel *panel, const char *file)
{
	WMPixmap *pixmap;
	RColor color;
	int iwidth, iheight;

	color.red = 0xae;
	color.green = 0xaa;
	color.blue = 0xae;
	color.alpha = 0;
	iwidth = WMWidgetWidth(panel->iconView);
	iheight = WMWidgetHeight(panel->iconView);
	pixmap = WMCreateScaledBlendedPixmapFromFile(WMWidgetScreen(panel->win), file, &color, iwidth, iheight);

	if (!pixmap) {
		WMSetButtonEnabled(panel->okButton, False);

		WMSetLabelText(panel->iconView, _("Could not load image file "));

		WMSetLabelImage(panel->iconView, NULL);
	} else {
		WMSetButtonEnabled(panel->okButton, True);

		WMSetLabelText(panel->iconView, NULL);
		WMSetLabelImage(panel->iconView, pixmap);
		WMReleasePixmap(pixmap);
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
	char status[128];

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
		WMSetLabelImage(panel->iconView, NULL);
		WMSetTextFieldText(panel->fileField, "");
	}
	snprintf(status, sizeof(status), wIconBrowserIndexComplete(panel->index)
		 ? _("Icons: %d") : _("Searching folders... %d icons"), WMGetArrayItemCount(results));
	WMSetLabelText(panel->statusLabel, status);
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

	if (index < 0 || index >= WMGetArrayItemCount(panel->results))
		return;
	result = WMGetFromArray(panel->results, index);
	panel->selected = result->item;
	panel->selectedIndex = index;
	if (WMGetIconGridSelectedItem(panel->iconGrid) != index)
		WMSelectIconGridItem(panel->iconGrid, index);
	WMSetTextFieldText(panel->fileField, iconResultPath(panel, result));
	setViewedImage(panel, result->path);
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
		XFillRectangle(dpy, d, WMColorGC(panel->scr->white), x, 0, width, rect->size.height);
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
	WMDrawString(screen, d, panel->scr->black, panel->normalfont,
		     x + (width - textWidth) / 2, panel->thumbSize + 6, name, length);
}

static void iconGridSelected(WMIconGrid *grid, int index, void *data)
{
	IconPanel *panel = data;

	(void)grid;
	selectIcon(panel, index);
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

	if (self == panel->okButton && panel->selected) {
		panel->done = True;
		panel->result = True;
	} else if (self == panel->cancelButton) {
		panel->done = True;
		panel->result = False;
	}
}

Bool wIconChooserDialog(WScreen *scr, char **file, const char *instance, const char *class)
{
	WWindow *wwin;
	Window parent;
	IconPanel *panel;
	WMColor *color;
	WMFont *boldFont;
	Bool result;
	int wmScaleWidth, wmScaleHeight;
	int pwidth, pheight;
	int padding, spacing, em, listWidth, fontHeight;
	WMBox *column, *columns, *directories, *icons, *preview, *fileRow, *buttons, *searchRow;
	WMLabel *searchLabel;
	WMSize size, buttonSize, cancelSize, maximum;

	panel = wmalloc(sizeof(IconPanel));

	panel->scr = scr;
	panel->index = wIconBrowserIndexAcquire();
	panel->disabledCategories = WMCreateHashTable(WMStringHashCallbacks);
	panel->categoryButtons = WMCreateArrayWithDestructor(8, wfree);
	panel->selectedIndex = -1;
	panel->lastCount = -1;
#ifdef HAVE_GIO
	if (wPreferences.use_gtk_icon_theme)
		panel->themeIcons = wDesktopIconsCreate(NULL, wPreferences.icon_size, NULL, NULL);
#endif

	panel->win = WMCreateWindow(scr->wmscreen, "iconChooser");
	WMGetScaleBaseFromSystemFont(scr->wmscreen, &wmScaleWidth, &wmScaleHeight);
	padding = WMAX(WMScaleY(10), 1);
	spacing = WMAX(WMScaleY(5), 1);
	maximum = wGetDialogMaximumSize(scr, padding);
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
	preview = WMCreateBox(columns);

	boldFont = WMDefaultBoldSystemFont(scr->wmscreen);
	panel->normalfont = WMDefaultSystemFont(scr->wmscreen);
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

	color = WMWhiteColor(scr->wmscreen);
	WMSetLabelTextColor(panel->dirLabel, color);
	WMSetLabelTextColor(panel->iconLabel, color);
	WMReleaseColor(color);

	color = WMDarkGrayColor(scr->wmscreen);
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
	panel->iconList = WMGetIconGridList(panel->iconGrid);
	WMCreateEventHandler(WMWidgetView(panel->iconList), KeyPressMask, iconListEvent, panel);
	WMCreateEventHandler(WMWidgetView(panel->searchField), KeyPressMask, searchKeyEvent, panel);
	WMCreateEventHandler(WMWidgetView(panel->searchField), ButtonPressMask, focusSearch, panel);
	WMCreateEventHandler(WMWidgetView(panel->dirList), KeyPressMask, cancelKeyEvent, panel);

	panel->iconView = WMCreateLabel(preview);
	WMSetLabelImagePosition(panel->iconView, WIPOverlaps);
	WMSetLabelRelief(panel->iconView, WRSunken);
	WMSetLabelTextAlignment(panel->iconView, WACenter);
	WMSetLabelWraps(panel->iconView, True);
	buttonSize.width = buttonSize.height = WMAX(WMScaleX(75), 5 * fontHeight);
	WMPackBoxSubview(preview, panel->iconView, buttonSize, False, spacing);
	listWidth = WMAX(0, (int)maximum.width - 4 * padding - (int)buttonSize.width);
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
	WMPackBoxSubview(columns, icons, WMGetBoxMinimumSize(icons), True, padding);
	WMPackBoxSubview(columns, preview, WMGetBoxMinimumSize(preview), False, 0);
	WMPackBoxSubview(column, columns, WMGetBoxMinimumSize(columns), False, padding);
	WMMapSubwidgets(directories);
	WMMapSubwidgets(icons);
	WMMapSubwidgets(preview);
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
	WMPackBoxSubview(column, buttons, WMGetBoxMinimumSize(buttons), False, 0);
	WMMapSubwidgets(buttons);
#if 0
	panel->chooseButton = WMCreateCommandButton(panel->win);
	WMResizeWidget(panel->chooseButton, WMScaleX(110), WMScaleY(26));
	WMMoveWidget(panel->chooseButton, WMScaleX(150), WMScaleY(242));
	WMSetButtonText(panel->chooseButton, _("Choose File"));
	WMSetButtonAction(panel->chooseButton, buttonCallback, panel);
#endif
	size = WMGetBoxMinimumSize(column);
	WMResizeWidget(column, size.width, size.height);
	size = WMResizeWindowToFitContent(panel->win, column, maximum);
	pwidth = size.width;
	pheight = size.height;
	WMRealizeWidget(panel->win);
	WMMapSubwidgets(panel->win);
	WMMapSubwidgets(column);

	parent = XCreateSimpleWindow(dpy, scr->root_win, 0, 0, pwidth, pheight, 0, 0, 0);

	XReparentWindow(dpy, WMWidgetXID(panel->win), parent, 0, 0);

	{
		static const char *prefix = NULL;
		char *title;
		int len;
		WMPoint center;

		if (prefix == NULL)
			prefix = _("Icon Chooser");

		len = strlen(prefix)
			+ 2	// " ["
			+ (instance ? strlen(instance) : 0)
			+ 1	// "."
			+ (class ? strlen(class) : 0)
			+ 1	// "]"
			+ 1;	// final NUL

		title = wmalloc(len);
		strcpy(title, prefix);

		if (instance || class) {
			strcat(title, " [");
			if (instance != NULL)
				strcat(title, instance);
			if (instance && class)
				strcat(title, ".");
			if (class != NULL)
				strcat(title, class);
			strcat(title, "]");
		}

		center = getCenter(scr, pwidth, pheight);

		wwin = wManageInternalWindow(scr, parent, None, title, center.x, center.y, pwidth, pheight);
		wfree(title);
	}

	/* put icon paths in the list */
	listIconPaths(panel);
	WMAddNotificationObserver(searchChanged, panel, WMTextDidChangeNotification, panel->searchField);
	filterIcons(panel);
	panel->refreshTimer = WMAddTimerHandler(250, refreshTimer, panel);

	WMMapWidget(panel->win);

	wWindowMap(wwin);
	wSetFocusTo(scr, wwin);
	WMSetFocusToWidget(panel->searchField);

	while (!panel->done) {
		XEvent event;

		WMNextEvent(dpy, &event);
		WMHandleEvent(&event);
	}

	if (panel->result) {
		char *defaultPath, *wantedPath, *selectedName = NULL;
		const char *name = panel->selected->name;

		wantedPath = WMGetTextFieldText(panel->fileField);
#ifdef HAVE_GIO
		if (panel->selected->source->themed)
			selectedName = wThemeIconName(panel->themeDirectories,
						      panel->selected->source->path, name,
						      wPreferences.icon_path, wPreferences.icon_size);
#endif
		if (selectedName)
			*file = selectedName;
		else if ((defaultPath = FindIcon(name, wPreferences.icon_size))) {
			*file = wstrdup(strcmp(wantedPath, defaultPath) ? wantedPath : name);
			wfree(defaultPath);
		} else
			*file = wstrdup(wantedPath);
		wfree(wantedPath);
	} else {
		*file = NULL;
	}

	result = panel->result;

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

	WMUnmapWidget(panel->win);

	WMDestroyWidget(panel->win);
	WMFreeArray(panel->categoryButtons);

	wUnmanageWindow(wwin, False, False);

	wfree(panel);

	XDestroyWindow(dpy, parent);

	return result;
}

/*
 ***********************************************************************
 * Info Panel
 ***********************************************************************
 */

typedef struct {
	WScreen *scr;
	WWindow *wwin;
	WMWindow *win;
	WMLabel *logoL;
	WMLabel *name1L;
	WMFrame *lineF;
	WMLabel *name2L;
	WMLabel *versionL;
	WMLabel *infoL;
	WMLabel *copyrL;
} InfoPanel;

#define COPYRIGHT_TEXT  \
    "Copyright \xc2\xa9 1997-2006 Alfredo K. Kojima\n"\
    "Copyright \xc2\xa9 1998-2006 Dan Pascu\n"\
    "Copyright \xc2\xa9 2013-%hu Window Maker Developers Team"

static InfoPanel *infoPanel = NULL;

static void destroyInfoPanel(WCoreWindow *foo, void *data, XEvent *event)
{
	/* Parameter not used, but tell the compiler that it is ok */
	(void) foo;
	(void) data;
	(void) event;

	WMUnmapWidget(infoPanel);
	wUnmanageWindow(infoPanel->wwin, False, False);
	WMDestroyWidget(infoPanel->win);
	wfree(infoPanel);
	infoPanel = NULL;
}

char *getPrettyOSName(void)
{
	char line[200];
	char *token;
	char *posn = NULL;
	const char s[2] = "=";
	FILE *fp;

	fp = fopen("/etc/os-release", "r");
	if (!fp) {
		fp = fopen("/usr/lib/os-release", "r");
		if (!fp) {
			wwarning(_("no os-release file on the system"));
			return NULL;
		}
	}

	while (fgets(line, sizeof(line), fp) != NULL) {
		if (strncmp(line, "PRETTY_NAME", strlen("PRETTY_NAME")) == 0) {
			line[strcspn(line, "\r\n")] = 0;
			token = strtok(line, s);
			if (token) {
				//get straight to the second part of the line
				token = strtok(NULL, s);
				if (token) {
					//removing potential quotes
					char *dst = token;
					char *src = token;
					char c;

					while ((c = *src++) != '\0') {
						if (c == '\\') {
							*dst++ = c;
							if ((c = *src++) == '\0')
								break;
							*dst++ = c;
						} else if (c != '"' && c != '\'')
							*dst++ = c;
					}
					*dst = '\0';
					posn = wmalloc(strlen(token) + 1);
					strcpy(posn, token);
				}
			}
			break;
		}
	}
	fclose(fp);
	return posn;
}

void wShowInfoPanel(WScreen *scr)
{
	InfoPanel *panel;
	WMPixmap *logo;
	WMFont *font;
	char *strbuf = NULL;
	const char *separator;
	char buffer[256];
	Window parent;
	WWindow *wwin;
	WMPoint center;
	char **strl;
	int i, width = 50, sepHeight;
	char *visuals[] = {
		"StaticGray",
		"GrayScale",
		"StaticColor",
		"PseudoColor",
		"TrueColor",
		"DirectColor"
	};
	int wmScaleWidth, wmScaleHeight;
	int pwidth, pheight;
	int current_year = 2020;
	time_t s;
	struct tm *current_time;
	struct utsname uts;

	s = time(NULL);
	if (s) {
		current_time = localtime(&s);
		if (current_time->tm_year > (current_year - 1900))
			current_year = current_time->tm_year + 1900;
	}

	if (infoPanel) {
		if (infoPanel->scr == scr) {
			wRaiseFrame(infoPanel->wwin->frame->core);
			wSetFocusTo(scr, infoPanel->wwin);
		}
		return;
	}

	panel = wmalloc(sizeof(InfoPanel));

	panel->scr = scr;

	panel->win = WMCreateWindow(scr->wmscreen, "info");
	WMGetScaleBaseFromSystemFont(scr->wmscreen, &wmScaleWidth, &wmScaleHeight);
#if defined(HAVE_MALLOC_H) && defined(HAVE_MALLINFO2) && defined(DEBUG)
	pwidth = WMScaleX(432);
#else
	pwidth = WMScaleX(392);
#endif
	pheight = WMScaleY(270);
	WMResizeWidget(panel->win, pwidth, pheight);

	logo = WMCreateApplicationIconBlendedPixmap(scr->wmscreen, (RColor *) NULL);
	if (!logo) {
		logo = WMRetainPixmap(WMGetApplicationIconPixmap(scr->wmscreen));
	}
	if (logo) {
		panel->logoL = WMCreateLabel(panel->win);
		WMResizeWidget(panel->logoL, WMScaleX(64), WMScaleY(64));
		WMMoveWidget(panel->logoL, WMScaleX(30), WMScaleY(20));
		WMSetLabelImagePosition(panel->logoL, WIPImageOnly);
		WMSetLabelImage(panel->logoL, logo);
		WMReleasePixmap(logo);
	}

	sepHeight = WMScaleY(3);
	panel->name1L = WMCreateLabel(panel->win);
	WMResizeWidget(panel->name1L, WMScaleX(240), WMScaleY(30) + WMScaleY(2));
	WMMoveWidget(panel->name1L, WMScaleX(100), WMScaleY(30) - WMScaleY(2) - sepHeight);

	snprintf(buffer,
		sizeof(buffer),
		"Lucida Sans,Comic Sans MS,URW Gothic L,Trebuchet MS:italic:pixelsize=%d:antialias=true",
		WMScaleY(24));
	font = WMCreateFont(scr->wmscreen, buffer);
	strbuf = "Window Maker";
	if (font) {
		width = WMWidthOfString(font, strbuf, strlen(strbuf));
		WMSetLabelFont(panel->name1L, font);
		WMReleaseFont(font);
	}
	WMSetLabelTextAlignment(panel->name1L, WACenter);
	WMSetLabelText(panel->name1L, strbuf);

	panel->lineF = WMCreateFrame(panel->win);
	WMResizeWidget(panel->lineF, width, sepHeight);
	WMMoveWidget(panel->lineF, WMScaleX(100) + (WMScaleX(240) - width) / 2, WMScaleY(60) - sepHeight);
	WMSetFrameRelief(panel->lineF, WRSimple);
	WMSetWidgetBackgroundColor(panel->lineF, scr->black);

	panel->name2L = WMCreateLabel(panel->win);
	WMResizeWidget(panel->name2L, WMScaleX(240), WMScaleY(24));
	WMMoveWidget(panel->name2L, WMScaleX(100), WMScaleY(60));
	snprintf(buffer, sizeof(buffer), "URW Gothic L,Nimbus Sans L:pixelsize=%d:antialias=true", WMScaleY(16));
	font = WMCreateFont(scr->wmscreen, buffer);
	if (font) {
		WMSetLabelFont(panel->name2L, font);
		WMReleaseFont(font);
		font = NULL;
	}
	WMSetLabelTextAlignment(panel->name2L, WACenter);
	WMSetLabelText(panel->name2L, _("Window Manager for X"));

	snprintf(buffer, sizeof(buffer), _("Version %s"), VERSION);
	panel->versionL = WMCreateLabel(panel->win);
	WMResizeWidget(panel->versionL, WMScaleX(310), WMScaleY(16));
	WMMoveWidget(panel->versionL, WMScaleX(30), WMScaleY(95));
	WMSetLabelTextAlignment(panel->versionL, WARight);
	WMSetLabelText(panel->versionL, buffer);
	WMSetLabelWraps(panel->versionL, False);

	panel->copyrL = WMCreateLabel(panel->win);
	WMResizeWidget(panel->copyrL, WMScaleX(360), WMScaleY(60));
	WMMoveWidget(panel->copyrL, WMScaleX(15), WMScaleY(215));
	WMSetLabelTextAlignment(panel->copyrL, WALeft);

	snprintf(buffer, sizeof(buffer), COPYRIGHT_TEXT, current_year);
	WMSetLabelText(panel->copyrL, buffer);
	font = WMSystemFontOfSize(scr->wmscreen, WMScaleY(11));
	if (font) {
		WMSetLabelFont(panel->copyrL, font);
		WMReleaseFont(font);
		font = NULL;
	}

	strbuf = NULL;
	if (uname(&uts) != -1) {
		char *posn = getPrettyOSName();
		if (posn) {
			snprintf(buffer, sizeof(buffer), _("Running on: %s (%s)\n"), posn, uts.machine);
			free(posn);
		}
		else
			snprintf(buffer, sizeof(buffer), _("Running on: %s (%s)\n"), uts.sysname, uts.machine);
		strbuf = wstrappend(strbuf, buffer);
	}

	snprintf(buffer, sizeof(buffer), _("Using visual 0x%x: %s %ibpp "),
		 (unsigned)scr->w_visual->visualid, visuals[scr->w_visual->class], scr->w_depth);
	strbuf = wstrappend(strbuf, buffer);

	switch (scr->w_depth) {
	case 15:
		strbuf = wstrappend(strbuf, _("(32 thousand colors)\n"));
		break;
	case 16:
		strbuf = wstrappend(strbuf, _("(64 thousand colors)\n"));
		break;
	case 24:
	case 32:
		strbuf = wstrappend(strbuf, _("(16 million colors)\n"));
		break;
	case 30:
	case 40:
		strbuf = wstrappend(strbuf, _("(1 billion colors)\n"));
		break;
	default:
		snprintf(buffer, sizeof(buffer), _("(%d colors)\n"), 1 << scr->w_depth);
		strbuf = wstrappend(strbuf, buffer);
		break;
	}

#if defined(HAVE_MALLOC_H) && defined(HAVE_MALLINFO2)
	{
		struct mallinfo2 ma = mallinfo2();
		snprintf(buffer, sizeof(buffer),
#ifdef DEBUG
					_("Total memory allocated: %lu kB (in use: %lu kB, %lu free chunks)\n"),
#else
					_("Total memory allocated: %lu kB (in use: %lu kB)\n"),
#endif
					(ma.arena + ma.hblkhd) / 1024,
					(ma.uordblks + ma.hblkhd) / 1024
#ifdef DEBUG
					/*
					 * This information is representative of the memory
					 * fragmentation. In ideal case it should be 1, but
					 * that is never possible
					 */
					, ma.ordblks
#endif
					);

		strbuf = wstrappend(strbuf, buffer);
	}
#endif

	strbuf = wstrappend(strbuf, _("Image formats: "));
	strl = RSupportedFileFormats();
	separator = NULL;
	for (i = 0; strl[i] != NULL; i++) {
		if (separator != NULL)
			strbuf = wstrappend(strbuf, separator);
		strbuf = wstrappend(strbuf, strl[i]);
		separator = ", ";
	}

	strbuf = wstrappend(strbuf, _("\nAdditional support for: "));
	strbuf = wstrappend(strbuf, "WMSPEC");

#ifdef USE_MWM_HINTS
	strbuf = wstrappend(strbuf, ", MWM");
#endif

#ifdef USE_DOCK_XDND
	strbuf = wstrappend(strbuf, ", XDnD");
#endif

#ifdef USE_XRES
	strbuf = wstrappend(strbuf, ", XRes");
#endif

#ifdef USE_MAGICK
	strbuf = wstrappend(strbuf, ", ImageMagick");
#endif

#ifdef USE_XINERAMA
	strbuf = wstrappend(strbuf, _("\n"));
#ifdef SOLARIS_XINERAMA
	strbuf = wstrappend(strbuf, _("Solaris "));
#endif
	strbuf = wstrappend(strbuf, _("Xinerama: "));
	{
		char tmp[128];
		snprintf(tmp, sizeof(tmp) - 1, scr->xine_info.count > 1 ? _("%d head(s) found") : _("%d head found"), scr->xine_info.count);
		strbuf = wstrappend(strbuf, tmp);
	}
#endif

#ifdef USE_RANDR
	strbuf = wstrappend(strbuf, _("\n"));
	strbuf = wstrappend(strbuf, "RandR: ");
	if (w_global.xext.randr.supported)
		strbuf = wstrappend(strbuf, _("supported"));
	else
		strbuf = wstrappend(strbuf, _("unsupported"));
#endif

	panel->infoL = WMCreateLabel(panel->win);
#if defined(HAVE_MALLOC_H) && defined(HAVE_MALLINFO2) && defined(DEBUG)
	WMResizeWidget(panel->infoL, WMScaleX(430), WMScaleY(105));
#else
	WMResizeWidget(panel->infoL, WMScaleX(370), WMScaleY(105));
#endif
	WMMoveWidget(panel->infoL, WMScaleX(15), WMScaleY(115));
	WMSetLabelText(panel->infoL, strbuf);
	font = WMSystemFontOfSize(scr->wmscreen, WMScaleY(11));
	if (font) {
		WMSetLabelFont(panel->infoL, font);
		WMReleaseFont(font);
		font = NULL;
	}
	wfree(strbuf);

	WMRealizeWidget(panel->win);
	WMMapSubwidgets(panel->win);

	parent = XCreateSimpleWindow(dpy, scr->root_win, 0, 0, pwidth, pheight, 0, 0, 0);

	XReparentWindow(dpy, WMWidgetXID(panel->win), parent, 0, 0);

	WMMapWidget(panel->win);

	center = getCenter(scr, pwidth, pheight);
	wwin = wManageInternalWindow(scr, parent, None, _("Info"), center.x, center.y, pwidth, pheight);

	WSETUFLAG(wwin, no_closable, 0);
	WSETUFLAG(wwin, no_close_button, 0);
#ifdef XKB_BUTTON_HINT
	wFrameWindowHideButton(wwin->frame, WFF_LANGUAGE_BUTTON);
#endif
	wWindowUpdateButtonImages(wwin);
	wFrameWindowShowButton(wwin->frame, WFF_RIGHT_BUTTON);
	wwin->frame->on_click_right = destroyInfoPanel;

	wWindowMap(wwin);

	panel->wwin = wwin;
	infoPanel = panel;
}

/*
 ***********************************************************************
 * Legal Panel
 ***********************************************************************
 */

typedef struct {
	WScreen *scr;
	WWindow *wwin;
	WMWindow *win;
	WMFrame *frame;
	WMLabel *licenseL;
} LegalPanel;

static LegalPanel *legalPanel = NULL;

static void destroyLegalPanel(WCoreWindow * foo, void *data, XEvent * event)
{
	/* Parameter not used, but tell the compiler that it is ok */
	(void) foo;
	(void) data;
	(void) event;

	WMUnmapWidget(legalPanel->win);
	WMDestroyWidget(legalPanel->win);
	wUnmanageWindow(legalPanel->wwin, False, False);
	wfree(legalPanel);
	legalPanel = NULL;
}

void wShowLegalPanel(WScreen *scr)
{
	LegalPanel *panel;
	Window parent;
	WWindow *wwin;
	WMPoint center;
	int wmScaleWidth, wmScaleHeight;
	int pwidth, pheight;

	if (legalPanel) {
		if (legalPanel->scr == scr) {
			wRaiseFrame(legalPanel->wwin->frame->core);
			wSetFocusTo(scr, legalPanel->wwin);
		}
		return;
	}

	panel = wmalloc(sizeof(LegalPanel));
	panel->scr = scr;
	panel->win = WMCreateWindow(scr->wmscreen, "legal");
	WMGetScaleBaseFromSystemFont(scr->wmscreen, &wmScaleWidth, &wmScaleHeight);
	pwidth = WMScaleX(440);
	pheight = WMScaleY(270);
	WMResizeWidget(panel->win, pwidth, pheight);

	panel->frame = WMCreateFrame(panel->win);
	WMResizeWidget(panel->frame, pwidth - (2 * WMScaleX(10)), pheight - (2 * WMScaleY(10)));
	WMMoveWidget(panel->frame, WMScaleX(10), WMScaleY(10));
	WMSetFrameTitle(panel->frame, NULL);

	panel->licenseL = WMCreateLabel(panel->frame);
	WMSetLabelWraps(panel->licenseL, True);
	WMResizeWidget(panel->licenseL, pwidth - (4 * WMScaleX(10)), pheight - (4 * WMScaleY(10)));
	WMMoveWidget(panel->licenseL, WMScaleX(8), WMScaleY(8));
	WMSetLabelTextAlignment(panel->licenseL, WALeft);
	WMSetLabelText(panel->licenseL,
		       _("    Window Maker is free software; you can redistribute it and/or "
			 "modify it under the terms of the GNU General Public License as "
			 "published by the Free Software Foundation; either version 2 of the "
			 "License, or (at your option) any later version.\n\n"
			 "    Window Maker is distributed in the hope that it will be useful, "
			 "but WITHOUT ANY WARRANTY; without even the implied warranty "
			 "of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. "
			 "See the GNU General Public License for more details.\n\n"
			 "    You should have received a copy of the GNU General Public "
			 "License along with this program; if not, see "
			 "<https://www.gnu.org/licenses/>."));

	WMRealizeWidget(panel->win);
	WMMapSubwidgets(panel->win);
	WMMapSubwidgets(panel->frame);

	parent = XCreateSimpleWindow(dpy, scr->root_win, 0, 0, pwidth, pheight, 0, 0, 0);
	XReparentWindow(dpy, WMWidgetXID(panel->win), parent, 0, 0);
	center = getCenter(scr, pwidth, pheight);
	wwin = wManageInternalWindow(scr, parent, None, _("Legal"), center.x, center.y, pwidth, pheight);

	WSETUFLAG(wwin, no_closable, 0);
	WSETUFLAG(wwin, no_close_button, 0);
	wWindowUpdateButtonImages(wwin);
	wFrameWindowShowButton(wwin->frame, WFF_RIGHT_BUTTON);
#ifdef XKB_BUTTON_HINT
	wFrameWindowHideButton(wwin->frame, WFF_LANGUAGE_BUTTON);
#endif
	wwin->frame->on_click_right = destroyLegalPanel;
	panel->wwin = wwin;

	WMMapWidget(panel->win);
	wWindowMap(wwin);
	legalPanel = panel;
}

/*
 ***********************************************************************
 * Crashing Dialog Panel
 ***********************************************************************
 */

typedef struct _CrashPanel {
	WMWindow *win;		/* main window */

	WMLabel *iconL;		/* application icon */
	WMLabel *nameL;		/* title of panel */

	WMFrame *sepF;		/* separator frame */

	WMLabel *noteL;		/* Title of note */
	WMLabel *note2L;	/* body of note with what happened */

	WMFrame *whatF;		/* "what to do next" frame */
	WMPopUpButton *whatP;	/* action selection popup button */

	WMButton *okB;		/* ok button */

	Bool done;		/* if finished with this dialog */
	int action;		/* what to do after */

	KeyCode retKey;
	KeyCode upKey;
	KeyCode downKey;

} CrashPanel;

static void handleKeyPress(XEvent * event, void *clientData)
{
	CrashPanel *panel = (CrashPanel *) clientData;

	if (event->xkey.keycode == panel->retKey) {
		WMPerformButtonClick(panel->okB);
		return;
	}

	if (event->xkey.keycode == panel->upKey) {
		WMSelectPopUpButtonPreviousItem(panel->whatP);
		return;
	}

	if (event->xkey.keycode == panel->downKey) {
		WMSelectPopUpButtonNextItem(panel->whatP);
		return;
	}
}

static void okButtonCallback(void *self, void *clientData)
{
	CrashPanel *panel = (CrashPanel *) clientData;

	/* Parameter not used, but tell the compiler that it is ok */
	(void) self;

	panel->done = True;
}

static void setCrashAction(void *self, void *clientData)
{
	WMPopUpButton *pop = (WMPopUpButton *) self;
	CrashPanel *panel = (CrashPanel *) clientData;

	panel->action = WMGetPopUpButtonSelectedItem(pop);
}

/* Make this read the logo from a compiled in pixmap -Dan */
static WMPixmap *getWindowMakerIconImage(WMScreen *scr)
{
	WMPixmap *pix = NULL;
	char *path = NULL;

	/* Get the Logo icon, without the default icon */
	path = get_icon_filename("Logo", "WMPanel", NULL, False);

	if (path) {
		RColor gray;

		gray.red = 0xae;
		gray.green = 0xaa;
		gray.blue = 0xae;
		gray.alpha = 0;

		pix = WMCreateBlendedPixmapFromFile(scr, path, &gray);
		wfree(path);
	}

	return pix;
}

#define PWIDTH	295
#define PHEIGHT	345

int wShowCrashingDialogPanel(int whatSig)
{
	CrashPanel *panel;
	WMScreen *scr;
	WMFont *font;
	WMPixmap *logo;
	int screen_no, scr_width, scr_height;
	int action;
	char buf[256];

	screen_no = DefaultScreen(dpy);
	scr_width = WidthOfScreen(ScreenOfDisplay(dpy, screen_no));
	scr_height = HeightOfScreen(ScreenOfDisplay(dpy, screen_no));

	scr = WMCreateScreen(dpy, screen_no);
	if (!scr) {
		werror(_("cannot open connection for crashing dialog panel. Aborting."));
		return WMAbort;
	}

	panel = wmalloc(sizeof(CrashPanel));

	panel->retKey = XKeysymToKeycode(dpy, XK_Return);
	panel->upKey = XKeysymToKeycode(dpy, XK_Up);
	panel->downKey = XKeysymToKeycode(dpy, XK_Down);

	panel->win = WMCreateWindow(scr, "crashingDialog");
	WMResizeWidget(panel->win, PWIDTH, PHEIGHT);
	WMMoveWidget(panel->win, (scr_width - PWIDTH) / 2, (scr_height - PHEIGHT) / 2);

	logo = getWindowMakerIconImage(scr);
	if (logo) {
		panel->iconL = WMCreateLabel(panel->win);
		WMResizeWidget(panel->iconL, 64, 64);
		WMMoveWidget(panel->iconL, 10, 10);
		WMSetLabelImagePosition(panel->iconL, WIPImageOnly);
		WMSetLabelImage(panel->iconL, logo);
	}

	panel->nameL = WMCreateLabel(panel->win);
	WMResizeWidget(panel->nameL, 200, 30);
	WMMoveWidget(panel->nameL, 80, 25);
	WMSetLabelTextAlignment(panel->nameL, WALeft);
	font = WMBoldSystemFontOfSize(scr, 24);
	WMSetLabelFont(panel->nameL, font);
	WMReleaseFont(font);
	WMSetLabelText(panel->nameL, _("Fatal error"));

	panel->sepF = WMCreateFrame(panel->win);
	WMResizeWidget(panel->sepF, PWIDTH + 4, 2);
	WMMoveWidget(panel->sepF, -2, 80);

	panel->noteL = WMCreateLabel(panel->win);
	WMResizeWidget(panel->noteL, PWIDTH - 20, 40);
	WMMoveWidget(panel->noteL, 10, 90);
	WMSetLabelTextAlignment(panel->noteL, WAJustified);
	snprintf(buf, sizeof(buf), _("Window Maker received signal %i."), whatSig);
	WMSetLabelText(panel->noteL, buf);

	panel->note2L = WMCreateLabel(panel->win);
	WMResizeWidget(panel->note2L, PWIDTH - 20, 100);
	WMMoveWidget(panel->note2L, 10, 130);
	WMSetLabelTextAlignment(panel->note2L, WALeft);
	snprintf(buf, sizeof(buf), /* Comment for the PO file: the %s is an email address */
	         _(" This fatal error occurred probably due to a bug."
	           " Please fill the included BUGFORM and report it to %s."),
	         PACKAGE_BUGREPORT);
	WMSetLabelText(panel->note2L, buf);
	WMSetLabelWraps(panel->note2L, True);

	panel->whatF = WMCreateFrame(panel->win);
	WMResizeWidget(panel->whatF, PWIDTH - 20, 50);
	WMMoveWidget(panel->whatF, 10, 240);
	WMSetFrameTitle(panel->whatF, _("What do you want to do now?"));

	panel->whatP = WMCreatePopUpButton(panel->whatF);
	WMResizeWidget(panel->whatP, PWIDTH - 20 - 70, 20);
	WMMoveWidget(panel->whatP, 35, 20);
	WMSetPopUpButtonPullsDown(panel->whatP, False);
	WMSetPopUpButtonText(panel->whatP, _("Select action"));
	WMAddPopUpButtonItem(panel->whatP, _("Abort and leave a core file"));
	WMAddPopUpButtonItem(panel->whatP, _("Restart Window Maker"));
	WMAddPopUpButtonItem(panel->whatP, _("Start alternate window manager"));
	WMSetPopUpButtonAction(panel->whatP, setCrashAction, panel);
	WMSetPopUpButtonSelectedItem(panel->whatP, WMRestart);
	panel->action = WMRestart;

	WMMapSubwidgets(panel->whatF);

	panel->okB = WMCreateCommandButton(panel->win);
	WMResizeWidget(panel->okB, 80, 26);
	WMMoveWidget(panel->okB, 205, 309);
	WMSetButtonText(panel->okB, _("OK"));
	WMSetButtonImage(panel->okB, WMGetSystemPixmap(scr, WSIReturnArrow));
	WMSetButtonAltImage(panel->okB, WMGetSystemPixmap(scr, WSIHighlightedReturnArrow));
	WMSetButtonImagePosition(panel->okB, WIPRight);
	WMSetButtonAction(panel->okB, okButtonCallback, panel);

	panel->done = 0;

	WMCreateEventHandler(WMWidgetView(panel->win), KeyPressMask, handleKeyPress, panel);

	WMRealizeWidget(panel->win);
	WMMapSubwidgets(panel->win);

	WMMapWidget(panel->win);

	XSetInputFocus(dpy, WMWidgetXID(panel->win), RevertToParent, CurrentTime);

	while (!panel->done) {
		XEvent event;

		WMNextEvent(dpy, &event);
		WMHandleEvent(&event);
	}

	action = panel->action;

	WMUnmapWidget(panel->win);
	WMDestroyWidget(panel->win);
	wfree(panel);

	return action;
}
