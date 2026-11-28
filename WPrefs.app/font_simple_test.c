#include "WPrefs.h"
#undef NDEBUG
#include <assert.h>
#include "FontSimple.c"

static WMPropList *domain;
static int xErrors;

char *GetStringForKey(const char *key)
{
	WMPropList *name = WMCreatePLString(key);
	WMPropList *value = WMGetFromPLDictionary(domain, name);

	WMReleasePropList(name);
	return value ? WMGetFromPLString(value) : NULL;
}

void SetStringForKey(const char *text, const char *key)
{
	WMPropList *name = WMCreatePLString(key);
	WMPropList *value = WMCreatePLString(text);

	WMPutInPLDictionary(domain, name, value);
	WMReleasePropList(name);
	WMReleasePropList(value);
}

void AddSection(Panel *panel, const char *icon)
{
	(void)panel;
	(void)icon;
}

static int xError(Display *display, XErrorEvent *event)
{
	char text[256];

	XGetErrorText(display, event->error_code, text, sizeof(text));
	fprintf(stderr, "X error: %s\n", text);
	xErrors++;
	return 0;
}

static void drain(Display *display)
{
	XEvent event;

	XSync(display, False);
	while (XPending(display)) {
		XNextEvent(display, &event);
		WMHandleEvent(&event);
	}
	XSync(display, False);
	assert(xErrors == 0);
}

static void key(Display *display, WMView *view, KeySym symbol)
{
	XEvent event;

	memset(&event, 0, sizeof(event));
	event.xkey.type = KeyPress;
	event.xkey.display = display;
	event.xkey.window = view->window;
	event.xkey.root = DefaultRootWindow(display);
	event.xkey.keycode = XKeysymToKeycode(display, symbol);
	event.xkey.same_screen = True;
	WMHandleEvent(&event);
}

static void clickList(_Panel *panel, int y)
{
	Display *display = WMScreenDisplay(WMWidgetScreen(panel->box));
	XEvent event;

	memset(&event, 0, sizeof(event));
	event.xbutton.display = display;
	event.xbutton.window = W_VIEW(panel->familyList)->window;
	event.xbutton.root = DefaultRootWindow(display);
	event.xbutton.button = Button1;
	event.xbutton.x = WMGetScrollerWidth(WMGetListScroller(panel->familyList)) + 8;
	event.xbutton.y = y;
	event.xbutton.same_screen = True;
	event.xbutton.type = ButtonPress;
	WMHandleEvent(&event);
	event.xbutton.type = ButtonRelease;
	WMHandleEvent(&event);
}

static void bounds(WMView *view)
{
	for (WMView *child = view->childrenList; child; child = child->nextSister) {
		assert(child->pos.x >= 0 && child->pos.y >= 0);
		assert(child->pos.x + child->size.width <= view->size.width);
		assert(child->pos.y + child->size.height <= view->size.height);
		bounds(child);
	}
}

static double pixelSize(const char *name)
{
	FcPattern *pattern = FcNameParse((FcChar8 *)name);
	double size;

	assert(pattern);
	assert(FcPatternGetDouble(pattern, FC_PIXEL_SIZE, 0, &size) == FcResultMatch);
	FcPatternDestroy(pattern);
	return size;
}

static void testPreviewCache(_Panel *panel)
{
	FontRow *row = &panel->rows[0];
	WMScreen *screen = WMWidgetScreen(panel->box);
	FcPattern *pattern = FcNameParse((FcChar8 *)"sans:pixelsize=10");
	WMFont *first, *second;
	int cached = 0;

	assert(pattern);
	first = previewFont(row, 0, pattern);
	assert(first && previewFont(row, 0, pattern) == first);
	FcPatternDel(pattern, FC_PIXEL_SIZE);
	FcPatternAddDouble(pattern, FC_PIXEL_SIZE, 20);
	second = previewFont(row, 0, pattern);
	assert(second && second != first);
	FcPatternDel(pattern, FC_PIXEL_SIZE);
	FcPatternAddDouble(pattern, FC_PIXEL_SIZE, 20.5);
	assert(previewFont(row, 0, pattern) != second);
	{
		FcPattern *current = rowPattern(row);
		PreviewEntry *entry = previewEntry(row, 0, current, NULL);
		WMRect rect = { .pos = { 0, 0 }, .size = { 100, 40 } };
		Pixmap buffer = XCreatePixmap(screen->display, screen->rootWin, 100, 40, screen->depth);
		Pixmap normal;

		assert(entry);
		panel->activeRow = row;
		patternStyle(current, &panel->popupStyle);
		drawFamily(panel->familyList, 0, buffer, panel->fonts->families[0].name, 0, &rect);
		normal = entry->normal;
		assert(normal && !entry->selected);
		drawFamily(panel->familyList, 0, buffer, panel->fonts->families[0].name, 0, &rect);
		assert(entry->normal == normal);
		drawFamily(panel->familyList, 0, buffer, panel->fonts->families[0].name, WLDSSelected, &rect);
		assert(entry->selected && entry->normal == normal);
		rect.size.width = 80;
		drawFamily(panel->familyList, 0, buffer, panel->fonts->families[0].name, 0, &rect);
		assert(entry->normal && !entry->selected && entry->imageWidth == 80);
		panel->activeRow = NULL;
		FcPatternDestroy(current);
		XFreePixmap(screen->display, buffer);
	}
	if (panel->fonts->familyn >= 4) {
		for (int family = 0; family < 4; family++) {
			for (int size = 6; size <= 24; size++) {
				FcPatternDel(pattern, FC_PIXEL_SIZE);
				FcPatternAddDouble(pattern, FC_PIXEL_SIZE, size);
				assert(previewFont(row, family, pattern));
			}
		}
		for (int i = 0; i < PREVIEW_CACHE_SIZE; i++)
			cached += panel->previewCache[i].font != NULL;
		assert(cached == PREVIEW_CACHE_SIZE);
	}
	FcPatternDestroy(pattern);
}

int main(int argc, char **argv)
{
	const char *original = "sans serif:pixelsize=17.5:antialias=false";
	const char *missing = "Missing Test Family:pixelsize=18:antialias=false";
	int sizes[] = { 11, 24, 32 };
	WMSize previous = { 0, 0 };
	Display *display;
	WMScreen *screen;
	char root[] = "/tmp/wmaker-font-test-XXXXXX";

	if (!getenv("DISPLAY"))
		return 77;
	assert(mkdtemp(root));
	assert(setenv("WMAKER_USER_ROOT", root, 1) == 0);
	WMInitializeApplication("font_simple_test", &argc, argv);
	display = XOpenDisplay(NULL);
	assert(display);
	XSetErrorHandler(xError);
	screen = WMCreateScreen(display, DefaultScreen(display));
	domain = WMCreatePLDictionary(NULL, NULL);
	for (int n = 0; n < 3; n++) {
		WMFont *font = WMSystemFontOfSize(screen, sizes[n]);
		WMWindow *window;
		_Panel *panel;
		WMSize size;
		char *before;

		assert(font);
		WMSetWidgetDefaultFont(screen, font);
		WMReleaseFont(font);
		for (int i = 0; i < 6; i++)
			SetStringForKey(original, fontOptions[i].option);
		SetStringForKey(missing, "MenuTitleFont");
		SetStringForKey("sans serif:style=Bold:pixelsize=14:antialias=false", "MenuTextFont");
		SetStringForKey("Sans:pixelsize=12", "IconTitleFont");
		SetStringForKey("sans serif:size=14", "ClipTitleFont");
		SetStringForKey("serif:pixelsize=96", "LargeDisplayFont");
		window = WMCreateWindow(screen, "fontTest");
		WMRealizeWidget(window);
		panel = (_Panel *)InitFontSimple(window);
		createPanel((Panel *)panel);
		size = WMGetBoxMinimumSize(panel->box);
		assert(size.width > previous.width && size.height > previous.height);
		previous = size;
		WMResizeWidget(window, size.width + 4, size.height + 4);
		WMMapWidget(window);
		drain(display);
		bounds(WMWidgetView(panel->box));
		assert(WMGetListNumberOfRows(panel->familyList) == panel->fonts->familyn);
		assert(strcmp(panel->rows[0].name, original) == 0);
		assert(strcmp(panel->rows[1].name, missing) == 0);
		assert(panel->rows[1].familyIndex == -1);
		assert(!WMGetPopUpButtonEnabled(panel->rows[1].style));
		assert(panel->rows[3].familyIndex >= 0);
		assert(WMGetPopUpButtonEnabled(panel->rows[3].style));
		{
			WMMenuItem *item = WMGetPopUpButtonMenuItem(panel->rows[2].style,
					WMGetPopUpButtonSelectedItem(panel->rows[2].style));
			FontStyle *style = WMGetMenuItemRepresentedObject(item);
			FcPattern *pattern;
			FcChar8 *named;
			int weight;

			assert(style && style->weight == FC_WEIGHT_BOLD);
			openFamilyPopup(panel->rows[2].family, &panel->rows[2]);
			assert(panel->popupStyle.weight == FC_WEIGHT_BOLD);
			closeFamilyPopup(panel);
			WMSetPopUpButtonSelectedItem(panel->rows[2].size, 10);
			selectedStyleOrSize(panel->rows[2].size, &panel->rows[2]);
			pattern = rowPattern(&panel->rows[2]);
			assert(FcPatternGetString(pattern, FC_STYLE, 0, &named) == FcResultMatch);
			FcPatternDestroy(pattern);
			WMSetPopUpButtonSelectedItem(panel->rows[2].style, 0);
			selectedStyleOrSize(panel->rows[2].style, &panel->rows[2]);
			pattern = rowPattern(&panel->rows[2]);
			assert(FcPatternGetString(pattern, FC_STYLE, 0, &named) != FcResultMatch);
			assert(FcPatternGetInteger(pattern, FC_WEIGHT, 0, &weight) == FcResultMatch);
			assert(weight == FC_WEIGHT_NORMAL);
			FcPatternDestroy(pattern);
			assert(pixelSize(panel->rows[2].name) == 18);
		}
		assert(strcmp(WMGetPopUpButtonItem(panel->rows[0].size,
			WMGetPopUpButtonSelectedItem(panel->rows[0].size)), "17.5") == 0);
		assert(strcmp(WMGetPopUpButtonItem(panel->rows[5].size,
			WMGetPopUpButtonSelectedItem(panel->rows[5].size)), "96") == 0);
		assert(strtod(WMGetPopUpButtonItem(panel->rows[4].size,
			WMGetPopUpButtonSelectedItem(panel->rows[4].size)), NULL) > 10);
		testPreviewCache(panel);

		before = wstrdup(panel->rows[0].name);
		openFamilyPopup(panel->rows[0].family, &panel->rows[0]);
		drain(display);
		assert(panel->activeRow == &panel->rows[0]);
		assert(panel->pointerGrabbed && panel->keyboardGrabbed);
		WMSelectListItem(panel->familyList, 0);
		key(display, panel->popup.view, XK_Down);
		assert(WMGetListSelectedItemRow(panel->familyList) == 1);
		assert(panel->activeRow);
		key(display, panel->popup.view, XK_Escape);
		assert(!panel->activeRow);
		assert(strcmp(panel->rows[0].name, before) == 0);
		openFamilyPopup(panel->rows[0].family, &panel->rows[0]);
		key(display, panel->popup.view, XK_Return);
		assert(!panel->activeRow && strcmp(panel->rows[0].name, before) == 0);
		wfree(before);

		openFamilyPopup(panel->rows[0].family, &panel->rows[0]);
		WMSelectListItem(panel->familyList, panel->fonts->familyn - 2);
		key(display, panel->popup.view, XK_Return);
		assert(!panel->activeRow);
		assert(panel->rows[0].familyIndex == panel->fonts->familyn - 2);
		assert(pixelSize(panel->rows[0].name) == 17.5);
		assert(strstr(panel->rows[0].name, "antialias=False"));
		assert(strcmp(panel->rows[1].name, missing) == 0);
		assert(WMGetPopUpButtonNumberOfItems(panel->rows[0].style) == 4);

		WMSetPopUpButtonSelectedItem(panel->rows[0].style, 2);
		selectedStyleOrSize(panel->rows[0].style, &panel->rows[0]);
		assert(pixelSize(panel->rows[0].name) == 17.5);
		WMSetPopUpButtonSelectedItem(panel->rows[0].size, 10);
		selectedStyleOrSize(panel->rows[0].size, &panel->rows[0]);
		assert(pixelSize(panel->rows[0].name) == 18);
		assert(strstr(panel->rows[0].name, "antialias=False"));

		openFamilyPopup(panel->rows[2].family, &panel->rows[2]);
		WMSetListPosition(panel->familyList, 0);
		clickList(panel, 3);
		assert(!panel->activeRow);
		assert(panel->rows[2].familyIndex == 0);
		assert(strcmp(panel->rows[1].name, missing) == 0);

		openFamilyPopup(panel->rows[4].family, &panel->rows[4]);
		assert(panel->activeRow);
		hidePanel((Panel *)panel);
		assert(!panel->activeRow && !panel->pointerGrabbed && !panel->keyboardGrabbed);
		openFamilyPopup(panel->rows[3].family, &panel->rows[3]);
		WMSelectListItem(panel->familyList, 0);
		key(display, panel->popup.view, XK_Tab);
		assert(!panel->activeRow && panel->rows[3].familyIndex == 0);

		storeData(panel);
		assert(strcmp(GetStringForKey("WindowTitleFont"), panel->rows[0].name) == 0);
		assert(strcmp(GetStringForKey("MenuTitleFont"), missing) == 0);
		assert(strcmp(GetStringForKey("MenuTextFont"), panel->rows[2].name) == 0);
		assert(strcmp(GetStringForKey("ClipTitleFont"), "sans serif:size=14") == 0);
		{
			char *path = wdefaultspathfordomain("WMGLOBAL");
			WMPropList *saved = WMReadPropListFromFile(path);

			assert(saved);
			for (int i = 6; i < FONT_OPTION_COUNT; i++) {
				WMPropList *key = WMCreatePLString(fontOptions[i].option);
				WMPropList *value = WMGetFromPLDictionary(saved, key);

				assert(value && strcmp(WMGetFromPLString(value), panel->rows[i].name) == 0);
				WMReleasePropList(key);
			}
			WMReleasePropList(saved);
			wfree(path);
		}
		WMResizeWidget(window, size.width + 204, size.height + 204);
		bounds(WMWidgetView(panel->box));
		WMResizeWidget(window, size.width + 4, size.height + 4);
		bounds(WMWidgetView(panel->box));
		drain(display);
		prepareForClose((Panel *)panel);
		WMDestroyWidget(window);
		wfree(panel);
		drain(display);
	}
	WMReleasePropList(domain);
	WMReleaseApplication();
	XCloseDisplay(display);
	{
		char path[1024];

		snprintf(path, sizeof(path), "%s/Defaults/WMGLOBAL", root);
		assert(unlink(path) == 0);
		snprintf(path, sizeof(path), "%s/Defaults", root);
		assert(rmdir(path) == 0);
		assert(rmdir(root) == 0);
	}
	puts("Font configuration tests passed");
	return 0;
}
