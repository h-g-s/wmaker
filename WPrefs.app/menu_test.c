#include "WPrefs.h"
#undef NDEBUG
#include <assert.h>
#include <math.h>
#define wIconChooserCreate testCreateIconChooser
#include "Menu.c"
#undef wIconChooserCreate
#include "editmenu.c"
#include "../src/icon_chooser.c"

static int speed = 2;
static Bool align = True, wrap = True, scroll = False, vi = True;
static WMPropList *testIconPath, *testIconTheme;
static WMWindow *testWindow;
static IconPanel *activeChooser;

WMWindow *GetWindow(void)
{
	return testWindow;
}

WMPropList *GetObjectForKey(const char *key)
{
	if (!strcmp(key, "IconPath")) return testIconPath;
	if (!strcmp(key, "UseGTKIconTheme")) return testIconTheme;
	return NULL;
}

int GetIntegerForKey(const char *key)
{
	assert(!strcmp(key, "IconSize"));
	return 0;
}

IconPanel *testCreateIconChooser(WMScreen *screen, WMSize maximum, const char *paths,
				int size, int useTheme, Bool allowFileBrowse)
{
	assert(!strcmp(paths, TEST_IMAGE_PATH));
	assert(size == 64 && useTheme == (testIconTheme == NULL) && allowFileBrowse);
	activeChooser = wIconChooserCreate(screen, maximum, paths, size, useTheme, allowFileBrowse);
	return activeChooser;
}

static void chooseTestIcon(void *data)
{
	const char *name = data;
	int found = -1;

	while (!wIconCatalogStep(wIconBrowserIndexCatalog(activeChooser->index), 256))
		;
	WMSetTextFieldText(activeChooser->searchField, name);
	filterIcons(activeChooser);
	for (int i = 0; i < WMGetArrayItemCount(activeChooser->results); i++) {
		IconResult *result = WMGetFromArray(activeChooser->results, i);
		if (!strcmp(result->item->name, name))
			found = i;
	}
	assert(found >= 0);
	selectIcon(activeChooser, found);
	assert(activeChooser->selectedValid);
	buttonCallback(activeChooser->okButton, activeChooser);
}

static void cancelTestChooser(void *data)
{
	(void)data;
	buttonCallback(activeChooser->cancelButton, activeChooser);
}

#if defined(HAVE_GIO) && defined(USE_XPM)
static int filePanelWaits;

static WMButton *findFilePanelOK(WMView *view)
{
	for (WMView *child = view->childrenList; child; child = child->nextSister) {
		WMButton *found;

		if (child->self && WMWidgetClass(child->self) == WC_Button &&
		    WMGetButtonText(child->self) && !strcmp(WMGetButtonText(child->self), _("OK")))
			return child->self;
		found = findFilePanelOK(child);
		if (found)
			return found;
	}
	return NULL;
}

static void acceptFilePanel(void *data)
{
	WMScreen *screen = WMWidgetScreen(activeChooser->win);
	WMButton *ok;

	if (screen->modalView == WMWidgetView(activeChooser->win)) {
		assert(++filePanelWaits < 100);
		WMAddTimerHandler(50, acceptFilePanel, data);
		return;
	}
	WMSetFilePanelDirectory(WMGetOpenPanel(screen), data);
	ok = findFilePanelOK(screen->modalView);
	assert(ok);
	WMPerformButtonClick(ok);
}

static void browseTestIcon(void *data)
{
	Display *display = WMScreenDisplay(WMWidgetScreen(activeChooser->win));
	Window window = WMWidgetXID(activeChooser->chooseButton);
	XEvent event = { 0 };

	event.xbutton.display = display;
	event.xbutton.window = window;
	event.xbutton.root = DefaultRootWindow(display);
	event.xbutton.button = Button1;
	event.xbutton.x = event.xbutton.y = 5;
	event.xbutton.same_screen = True;
	event.type = ButtonPress;
	XSendEvent(display, window, False, ButtonPressMask, &event);
	event.type = ButtonRelease;
	XSendEvent(display, window, False, ButtonReleaseMask, &event);
	XFlush(display);
	filePanelWaits = 0;
	WMAddTimerHandler(100, acceptFilePanel, data);
}
#endif

char *LocateImage(const char *name)
{
	char *path = wmalloc(strlen(TEST_IMAGE_PATH) + strlen(name) + 7);

	sprintf(path, "%s/%s.tiff", TEST_IMAGE_PATH, name);
	return path;
}

Bool GetBoolForKey(const char *key)
{
	if (strcmp(key, "UseGTKIconTheme") == 0) return False;
	if (strcmp(key, "AlignSubmenus") == 0) return align;
	if (strcmp(key, "WrapMenus") == 0) return wrap;
	if (strcmp(key, "ScrollableMenus") == 0) return scroll;
	assert(strcmp(key, "ViKeyMenus") == 0);
	return vi;
}

void SetBoolForKey(Bool value, const char *key)
{
	if (strcmp(key, "AlignSubmenus") == 0) align = value;
	else if (strcmp(key, "WrapMenus") == 0) wrap = value;
	else if (strcmp(key, "ScrollableMenus") == 0) scroll = value;
	else {
		assert(strcmp(key, "ViKeyMenus") == 0);
		vi = value;
	}
}

int GetSpeedForKey(const char *key)
{
	assert(strcmp(key, "MenuScrollSpeed") == 0);
	return speed;
}

void SetSpeedForKey(int value, const char *key)
{
	assert(strcmp(key, "MenuScrollSpeed") == 0);
	speed = value;
}

void AddSection(Panel *panel, const char *icon)
{
	(void)panel;
	(void)icon;
}

char *capture_shortcut(Display *display, Bool *capturing, Bool convert_case)
{
	(void)display;
	assert(*capturing && !convert_case);
	return wstrdup("Control+F3");
}

static void bounds(WMView *view)
{
	if (view->self && WMWidgetClass(view->self) == WC_ScrollView)
		return;
	for (WMView *child = view->childrenList; child; child = child->nextSister) {
		if (child->pos.x + child->size.width > view->size.width ||
		    child->pos.y + child->size.height > view->size.height)
			fprintf(stderr, "Overflow: parent %u %ux%u, child %u at %d,%d size %ux%u\n",
				WMWidgetClass(view->self), view->size.width, view->size.height,
				WMWidgetClass(child->self), child->pos.x, child->pos.y, child->size.width, child->size.height);
		assert(child->pos.x >= 0 && child->pos.y >= 0);
		assert(child->pos.x + child->size.width <= view->size.width);
		assert(child->pos.y + child->size.height <= view->size.height);
		bounds(child);
	}
}

static void formBounds(_Panel *panel)
{
	int bottom = 0;

	for (int type = 0; type < LastInfo; type++)
		for (int i = 0; i < MAX_SECTION_SIZE && panel->sections[type][i]; i++) {
			WMWidget *widget = panel->sections[type][i];
			Bool visible = False;

			for (int j = 0; j < MAX_SECTION_SIZE && panel->sections[panel->currentType][j]; j++)
				if (panel->sections[panel->currentType][j] == widget)
					visible = True;
			assert(W_VIEW(widget)->flags.mapped == visible);
		}
	for (int i = 0; i < MAX_SECTION_SIZE && panel->sections[panel->currentType][i]; i++) {
		WMView *view = WMWidgetView(panel->sections[panel->currentType][i]);

		assert(view->pos.y >= bottom);
		assert(view->pos.x + view->size.width <= WMWidgetWidth(panel->optionsF));
		assert(view->pos.y + view->size.height <= WMWidgetHeight(panel->optionsF));
		bounds(view);
		bottom = view->pos.y + view->size.height;
	}
	if (panel->currentType == CommandInfo) {
		WMView *list = WMWidgetView(panel->icommandL);
		WMView *extra = WMWidgetView(panel->paramF);
		WMView *shortcut = WMWidgetView(panel->shortF);

		assert(extra->pos.y >= list->pos.y + list->size.height);
		assert(shortcut->pos.y >= extra->pos.y + extra->size.height);
		bounds(extra);
	}
}

static void factoryDestroyers(WEditMenu *menu)
{
	WEditMenuItem *item;

	for (int i = 0; (item = WGetEditMenuItem(menu, i)); i++) {
		WEditMenu *submenu = WGetEditMenuSubmenu(item);

		/* Factory parameters are borrowed literals; only clones own strings. */
		WSetEditMenuItemData(item, WGetEditMenuItemData(item), wfree);
		if (submenu)
			factoryDestroyers(submenu);
	}
}

static void submenuIndicator(_Panel *panel)
{
	WEditMenu *menu = panel->factory[0];
	WMScreen *screen = WMWidgetScreen(menu);
	int height = WMAX(8, WMFontHeight(panel->normalFont) / 2);
	int width = WMAX(4, height / 2);
	XImage *image;
	int blended = 0;

	image = XGetImage(screen->display, WMGetPixmapXID(menu->cascade[0]), 0, 0,
			  width, height, AllPlanes, ZPixmap);
	assert(image);
	assert(XGetPixel(image, width / 3, height / 2) == W_PIXEL(screen->black));
	for (int y = 0; y < height; y++)
		for (int x = 0; x < width; x++) {
			unsigned long pixel = XGetPixel(image, x, y);

			if (pixel != W_PIXEL(screen->black) && pixel != W_PIXEL(screen->gray))
				blended++;
		}
	assert(blended > 0);
	XDestroyImage(image);
}

static void entrySyntax(void)
{
	const char *invalid[] = {
		"(Run, ICON)", "(Run, ICON, icon.png)", "(Run, ICON, (), EXEC, xterm)",
		"(Run, ICON, one.png, ICON, two.png, EXEC, xterm)",
		"(Run, SHORTCUT, key, SHORTCUT, key, EXEC, xterm)",
		"(Run, ICON, icon.png, SHORTCUT)", "(Run, ICON, icon.png, EXEC, ())"
	};
	WMenuEntrySpec spec;
	WMPropList *entry = WMCreatePropListFromDescription("(Run, EXEC, xterm)");

	assert(wMenuParseEntry(entry, &spec));
	assert(!spec.icon && !spec.shortcut);
	WMReleasePropList(entry);
	for (unsigned int i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		entry = WMCreatePropListFromDescription(invalid[i]);
		assert(entry && !wMenuParseEntry(entry, &spec));
		WMReleasePropList(entry);
	}
}

int main(int argc, char **argv)
{
	int sizes[] = { 11, 24, 32 };
	WMSize previous = { 0, 0 };
	int previousCloseSize = 0;
	Display *display;
	WMScreen *screen;
	char root[] = "/tmp/wmaker-menu-test-XXXXXX";
	char *path;
#if defined(HAVE_GIO) && defined(USE_XPM)
	char *themeDir, *themeFile, *iconFile, *configDir, *configFile, *dataDir;
#endif
	WMPropList *source;
	WMenuEntrySpec spec;
	const char *menu =
		"(Applications, (Run, ICON, \"terminal.png\", SHORTCUT, \"Control+F1\", SHEXEC, \"xterm\"),"
		"(Exit, SHORTCUT, \"Control+F2\", ICON, \"~/exit.png\", EXIT, QUICK), (Restart, RESTART, \"other-wm\"),"
		"(External, OPEN_MENU, \"/tmp/menu\"),"
		"(Pipe, OPEN_MENU, \"|| menu-command\"),"
		"(PLPipe, OPEN_PLMENU, \"| pl-command\"),"
		"(Files, ICON, \"files.png\", OPEN_MENU, \"-noext /tmp WITH opener\"),"
		"(Workspaces, WORKSPACE_MENU), (Windows, WINDOWS_MENU),"
		"(Nested, (Child, EXEC, \"nested-command\")),"
		"(Applications, APPLICATIONS_MENU),"
		"(Network, ICON, network.png, APPLICATIONS_MENU, Network))";

	entrySyntax();
	if (!getenv("DISPLAY"))
		return 77;
	assert(mkdtemp(root));
	assert(setenv("WMAKER_USER_ROOT", root, 1) == 0);
#if defined(HAVE_GIO) && defined(USE_XPM)
	dataDir = g_build_filename(root, "data", NULL);
	themeDir = g_build_filename(dataDir, "icons", "MenuTheme", "16", "apps", NULL);
	configDir = g_build_filename(root, "config", "gtk-4.0", NULL);
	assert(g_mkdir_with_parents(themeDir, 0700) == 0);
	assert(g_mkdir_with_parents(configDir, 0700) == 0);
	themeFile = g_build_filename(dataDir, "icons", "MenuTheme", "index.theme", NULL);
	iconFile = g_build_filename(themeDir, "menu-themed.xpm", NULL);
	configFile = g_build_filename(configDir, "settings.ini", NULL);
	assert(g_file_set_contents(themeFile,
		"[Icon Theme]\nName=MenuTheme\nDirectories=16/apps\n"
		"[16/apps]\nSize=16\nType=Fixed\nContext=Applications\n", -1, NULL));
	assert(g_file_set_contents(iconFile,
		"/* XPM */\nstatic char *icon[] = {\n"
		"\"2 2 1 1\",\n\". c #ff0000\",\n\"..\",\n\"..\"};\n", -1, NULL));
	assert(g_file_set_contents(configFile, "[Settings]\ngtk-icon-theme-name=MenuTheme\n", -1, NULL));
	char *configHome = g_build_filename(root, "config", NULL);
	char *emptyData = g_build_filename(root, "empty", NULL);
	assert(setenv("HOME", root, 1) == 0);
	assert(setenv("XDG_DATA_HOME", dataDir, 1) == 0);
	assert(setenv("XDG_DATA_DIRS", emptyData, 1) == 0);
	assert(setenv("XDG_CONFIG_HOME", configHome, 1) == 0);
	g_free(configHome);
	g_free(emptyData);
#endif
	WMInitializeApplication("menu_test", &argc, argv);
	display = XOpenDisplay(NULL);
	assert(display);
	screen = WMCreateScreen(display, DefaultScreen(display));
	WMPropList *iconDirectory = WMCreatePLString(TEST_IMAGE_PATH);
	testIconPath = WMCreatePLArray(iconDirectory, NULL);
	WMReleasePropList(iconDirectory);
	source = WMCreatePropListFromDescription(menu);
	assert(source);
	path = wdefaultspathfordomain("WMRootMenu");
	assert(WMWritePropListToFile(source, path));
	for (int n = 0; n < 3; n++) {
		WMFont *font = WMSystemFontOfSize(screen, sizes[n]);
		WMWindow *window;
		WMScrollView *viewport;
		WMFrame *content;
		_Panel *panel;
		WMSize size;
		WMPropList *saved, *roundtrip;
		WEditMenu *copy;
		WEditMenuItem *item, *clone;

		WMSetWidgetDefaultFont(screen, font);
		WMReleaseFont(font);
		font = WMBoldSystemFontOfSize(screen, sizes[n]);
		WMSetWidgetDefaultBoldFont(screen, font);
		WMReleaseFont(font);
		window = WMCreateWindow(screen, "menuTest");
		testWindow = window;
		viewport = WMCreateScrollView(window);
		content = WMCreateFrame(window);
		WMSetScrollViewRelief(viewport, WRFlat);
		WMSetScrollViewContentView(viewport, WMWidgetView(content));
		WMSetViewExpandsToParent(WMWidgetView(viewport), 0, 0, 0, 0);
		WMRealizeWidget(window);
		panel = (_Panel *)InitMenu(content);
		assert(panel->callbacks.automaticLayout);
		createPanel(panel);
		assert(WPrefsGetSpeedControlValue(&panel->preferences.speed) == speed);
		assert(WMGetButtonSelected(panel->preferences.aliyB) == align);
		assert(WMGetButtonSelected(panel->preferences.wrapB) == wrap);
		assert(WMGetButtonSelected(panel->preferences.autoB) == scroll);
		assert(WMGetButtonSelected(panel->preferences.autoC) == vi);
#ifdef HAVE_GIO
		assert(((ItemData *)WGetEditMenuItemData(WGetEditMenuItem(panel->factory[0], 0)))->type ==
		       ApplicationsInfo);
#endif
		assert(!panel->loaded && !panel->menu && !panel->menuPath);
		assert(W_VIEW(panel->box)->flags.realized);
		WMView *temporary = W_CreateUnmanagedTopView(screen);
		W_ResizeView(temporary, 100, 50);
		W_RealizeView(temporary);
		WMDrawString(screen, temporary->window, screen->black, panel->normalFont, 0, 0, "drag", 4);
		W_DestroyView(temporary);
		WMDrawString(screen, WMWidgetXID(panel->commandT), screen->black, panel->normalFont, 0, 0, "next", 4);
		XSync(display, False);
		size = WMGetBoxMinimumSize(panel->box);
		assert(size.width > previous.width && size.height > previous.height);
		previous = size;
		WMResizeWidget(window, size.width + 4, size.height + 4);
		WMResizeWidget(content, size.width + 4, size.height + 4);
		WMMapWidget(viewport);
		WMMapWidget(content);
		WMMapWidget(panel->box);
		WMMapWidget(window);
		submenuIndicator(panel);
		for (int larger = 0; larger < 2; larger++) {
			for (InfoType type = NoInfo; type < LastInfo; type++) {
				changeInfoType(panel, "Test item", type);
				formBounds(panel);
			}
			for (int palette = 0; palette < 3; palette++) {
				WMSetPopUpButtonSelectedItem(panel->typeP, palette);
				changedItemPad(panel->typeP, panel);
				assert(W_VIEW(panel->itemPad[palette])->flags.mapped);
				if (WMWidgetWidth(panel->factory[palette]) != WMGetScrollViewVisibleRect(panel->itemPad[palette]).size.width)
					fprintf(stderr, "Palette %d: factory %u, viewport %u, host %u\n", palette,
						WMWidgetWidth(panel->factory[palette]),
						WMGetScrollViewVisibleRect(panel->itemPad[palette]).size.width,
						WMWidgetWidth(panel->padHost));
				assert(WMWidgetWidth(panel->factory[palette]) ==
				       WMGetScrollViewVisibleRect(panel->itemPad[palette]).size.width);
			}
			WMResizeWidget(window, size.width + 204, size.height + 104);
			WMResizeWidget(content, size.width + 204, size.height + 104);
		}
		changeInfoType(panel, NULL, NoInfo);
		WMResizeWidget(window, 900, 500);
		WMRect visible = WMGetScrollViewVisibleRect(viewport);
		WMView *instructions = W_VIEW(panel->instructionsV);
		assert(W_VIEW(panel->box)->pos.x + W_VIEW(panel->optionsF)->pos.x +
		       instructions->pos.x + instructions->size.width <= visible.size.width);
		assert(W_VIEW(panel->box)->pos.y + W_VIEW(panel->optionsF)->pos.y +
		       instructions->pos.y + instructions->size.height <= visible.size.height);
		assert(WMWidgetWidth(panel->instructionsL) >=
		       WMGetScrollViewVisibleRect(panel->instructionsV).size.width);
		assert(WMWidgetHeight(panel->instructionsL) >=
		       WMGetLabelPreferredSizeForWidth(panel->instructionsL, WMWidgetWidth(panel->instructionsL)).height);
		WMResizeWidget(window, size.width + 204, size.height + 104);
		WMSetButtonText(panel->sgrabB, _("Cancel"));
		assert(WMWidgetWidth(panel->sgrabB) >= WMGetButtonPreferredSize(panel->sgrabB).width);
		WMSetButtonText(panel->sgrabB, _("Capture"));
		showMenus(panel);
		assert(panel->loaded && panel->menu);
		WMFont *noteFont = WMGetLabelFont(panel->saveLocationL);
		double instructionPixels, notePixels;
		assert(FcPatternGetDouble(panel->normalFont->font->pattern, FC_PIXEL_SIZE, 0,
					 &instructionPixels) == FcResultMatch);
		assert(FcPatternGetDouble(noteFont->font->pattern, FC_PIXEL_SIZE, 0, &notePixels) == FcResultMatch);
		assert(fabs(notePixels - instructionPixels * 0.6) < 0.01);
		assert(strstr(WMGetLabelText(panel->saveLocationL), path));
		assert(!strstr(WMGetLabelText(panel->instructionsL), path));
		changeInfoType(panel, NULL, NoInfo);
		WMResizeWidget(window, 900, 500);
		bounds(W_VIEW(panel->instructionsContent));
		assert(WMWidgetHeight(panel->instructionsContent) >=
		       W_VIEW(panel->preferences.box)->pos.y + WMWidgetHeight(panel->preferences.box));
		WMResizeWidget(window, 400, 350);
		assert(WMGetScrollViewHorizontalScroller(panel->instructionsV));
		assert(WMGetScrollViewVerticalScroller(panel->instructionsV));
		bounds(W_VIEW(panel->instructionsContent));
		WMResizeWidget(window, size.width + 204, size.height + 104);
		copy = panel->menu;
		showMenus(panel);
		assert(copy == panel->menu);
		hideMenus(panel);
		for (int i = 0; (item = WGetEditMenuItem(panel->menu, i)); i++) {
			menuItemSelected(&menuDelegate, panel->menu, item);
			formBounds(panel);
		}
		WEditMenu *submenu = WGetEditMenuSubmenu(WGetEditMenuItem(panel->menu, 9));
		WMWidget *close = NULL;
		WTearOffEditMenu(panel->menu, submenu);
		for (WMView *row = W_VIEW(submenu)->childrenList; row; row = row->nextSister)
			for (WMView *child = row->childrenList; child; child = child->nextSister)
				if (WMWidgetClass(child->self) == WC_Button)
					close = child->self;
		assert(close);
		assert(WMWidgetWidth(close) > previousCloseSize);
		previousCloseSize = WMWidgetWidth(close);
		bounds(W_VIEW(submenu));
		WSetEditMenuMinSize(submenu, wmksize(WMWidgetWidth(submenu) + 100, 0));
		bounds(W_VIEW(submenu));
		item = WGetEditMenuItem(panel->menu, 0);
		menuItemSelected(&menuDelegate, panel->menu, item);
		ItemData *runData = WGetEditMenuItemData(item);
		assert(strcmp(runData->icon, "terminal.png") == 0);
		if (n == 0) {
			testIconTheme = WMCreatePLString("NO");
			WMAddTimerHandler(10, chooseTestIcon, "menus.tiff");
			iconClicked(panel->iconBrowseB, panel);
			assert(!strcmp(runData->icon, "menus.tiff"));
			WMPropList *chosen = processData("Run", runData);
			assert(wMenuParseEntry(chosen, &spec) && !strcmp(spec.icon, "menus.tiff"));
			WMReleasePropList(chosen);
#if defined(HAVE_GIO) && defined(USE_XPM)
			WMAddTimerHandler(10, browseTestIcon, iconFile);
			iconClicked(panel->iconBrowseB, panel);
			assert(!strcmp(runData->icon, iconFile));
#endif
			WMReleasePropList(testIconTheme);
			testIconTheme = NULL;
#if defined(HAVE_GIO) && defined(USE_XPM)
			WMAddTimerHandler(10, chooseTestIcon, "menu-themed.xpm");
			iconClicked(panel->iconBrowseB, panel);
			assert(!strcmp(runData->icon, "menu-themed"));
			chosen = processData("Run", runData);
			assert(wMenuParseEntry(chosen, &spec) && !strcmp(spec.icon, "menu-themed"));
			WMReleasePropList(chosen);
#endif
			WMAddTimerHandler(10, cancelTestChooser, NULL);
			iconClicked(panel->iconBrowseB, panel);
#if defined(HAVE_GIO) && defined(USE_XPM)
			assert(!strcmp(runData->icon, "menu-themed"));
#else
			assert(!strcmp(runData->icon, "menus.tiff"));
#endif
			WMSetTextFieldText(panel->iconT, "terminal.png");
			updateMenuItem(panel, item, panel->iconT);
		}
		char *iconText = WMGetTextFieldText(panel->iconT);
		assert(strcmp(iconText, "terminal.png") == 0);
		wfree(iconText);
		WMSetTextFieldText(panel->iconT, "/tmp/custom icon.png");
		updateMenuItem(panel, item, panel->iconT);
		clone = WInsertMenuItemWithTitle(panel->menu, 1, "Copied Run");
		menuItemCloned(&menuDelegate, panel->menu, item, clone);
		ItemData *cloneData = WGetEditMenuItemData(clone);
		assert(cloneData->icon != runData->icon);
		assert(strcmp(cloneData->icon, "/tmp/custom icon.png") == 0);
		iconClicked(panel->iconClearB, panel);
		assert(!notblank(runData->icon));
		assert(strcmp(cloneData->icon, "/tmp/custom icon.png") == 0);
		assert(strcmp(runData->param.exec.command, "xterm") == 0);
		assert(strcmp(runData->param.exec.shortcut, "Control+F1") == 0);
		WMPropList *withoutIcon = processData("Run", runData);
		assert(wMenuParseEntry(withoutIcon, &spec));
		assert(!spec.icon && spec.shortcut);
		WMReleasePropList(withoutIcon);
		WRemoveEditMenuItem(panel->menu, clone);
		WMSetTextFieldText(panel->iconT, "/tmp/custom icon.png");
		updateMenuItem(panel, item, panel->iconT);
		WMSetTextFieldText(panel->commandT, "updated-command");
		updateMenuItem(panel, item, panel->commandT);
		assert(strcmp(((ItemData *)WGetEditMenuItemData(item))->param.exec.command, "updated-command") == 0);
		WMSetTextFieldText(panel->shortT, "Mod1+F2");
		updateMenuItem(panel, item, panel->shortT);
		panel->currentItem = item;
		sgrabClicked(panel->sgrabB, panel);
		assert(strcmp(((ItemData *)WGetEditMenuItemData(item))->param.exec.shortcut, "Control+F3") == 0);
		sgrabClicked(panel->sclearB, panel);
		assert(!notblank(((ItemData *)WGetEditMenuItemData(item))->param.exec.shortcut));
		item = WGetEditMenuItem(panel->menu, 1);
		menuItemSelected(&menuDelegate, panel->menu, item);
		assert(strcmp(((ItemData *)WGetEditMenuItemData(item))->icon, "~/exit.png") == 0);
		assert(W_VIEW(panel->quickB)->flags.mapped);
		WMSetButtonSelected(panel->quickB, False);
		buttonClicked(panel->quickB, panel);
		assert(!((ItemData *)WGetEditMenuItemData(item))->param.command.parameter);
		item = WGetEditMenuItem(panel->menu, 2);
		menuItemSelected(&menuDelegate, panel->menu, item);
		assert(W_VIEW(panel->paramF)->flags.mapped);
		WMSetTextFieldText(panel->paramT, "replacement-wm");
		updateMenuItem(panel, item, panel->paramT);
		assert(strcmp(((ItemData *)WGetEditMenuItemData(item))->param.command.parameter, "replacement-wm") == 0);
		clone = WInsertMenuItemWithTitle(panel->menu, 1, "Copied XTerm");
		menuItemCloned(&menuDelegate, panel->menu, WGetEditMenuItem(panel->factory[1], 0), clone);
		assert(strcmp(((ItemData *)WGetEditMenuItemData(clone))->param.exec.command,
			      "xterm -sb -sl 2000 -bg black -fg white") == 0);
		WRemoveEditMenuItem(panel->menu, clone);
		item = WGetEditMenuItem(panel->menu, 10);
		menuItemSelected(&menuDelegate, panel->menu, item);
		assert(panel->currentType == ApplicationsInfo);
		assert(WMGetPopUpButtonSelectedItem(panel->applicationsP) == 0);
		assert(!((ItemData *)WGetEditMenuItemData(item))->param.applications.category);
		unsigned int terminal;
		for (terminal = 0; terminal < WM_APPLICATION_CATEGORY_COUNT; terminal++)
			if (strcmp(wApplicationsCategories[terminal].id, "TerminalEmulator") == 0)
				break;
		assert(terminal < WM_APPLICATION_CATEGORY_COUNT);
		WMSetPopUpButtonSelectedItem(panel->applicationsP, terminal);
		buttonClicked(panel->applicationsP, panel);
		assert(strcmp(((ItemData *)WGetEditMenuItemData(item))->param.applications.category,
			      "TerminalEmulator") == 0);
		clone = WInsertMenuItemWithTitle(panel->menu, 1, "Copied Applications");
		menuItemCloned(&menuDelegate, panel->menu, item, clone);
		assert(((ItemData *)WGetEditMenuItemData(clone))->param.applications.category !=
		       ((ItemData *)WGetEditMenuItemData(item))->param.applications.category);
		WMSetPopUpButtonSelectedItem(panel->applicationsP, 0);
		buttonClicked(panel->applicationsP, panel);
		assert(!((ItemData *)WGetEditMenuItemData(item))->param.applications.category);
		assert(strcmp(((ItemData *)WGetEditMenuItemData(clone))->param.applications.category,
			      "TerminalEmulator") == 0);
		WRemoveEditMenuItem(panel->menu, clone);
		item = WGetEditMenuItem(panel->menu, 11);
		menuItemSelected(&menuDelegate, panel->menu, item);
		assert(strcmp(((ItemData *)WGetEditMenuItemData(item))->param.applications.category, "Network") == 0);
		assert(strcmp(((ItemData *)WGetEditMenuItemData(item))->icon, "network.png") == 0);
		formBounds(panel);
		saved = buildPLFromMenu(panel);
		copy = buildSubmenu(panel, saved);
		roundtrip = processSubmenu(copy);
		assert(WMIsPropListEqualTo(saved, roundtrip));
		WMReleasePropList(roundtrip);
		WMDestroyWidget(copy);
		storeData(panel);
		roundtrip = WMReadPropListFromFile(path);
		assert(WMIsPropListEqualTo(saved, roundtrip));
		WMReleasePropList(roundtrip);
		WPrefsSetSpeedControlValue(&panel->preferences.speed, (speed + 1) % 5);
		WMPerformButtonClick(align ? panel->preferences.alinB : panel->preferences.aliyB);
		WMSetButtonSelected(panel->preferences.wrapB, !wrap);
		WMSetButtonSelected(panel->preferences.autoB, !scroll);
		WMSetButtonSelected(panel->preferences.autoC, !vi);
		int oldSpeed = speed;
		Bool oldAlign = align, oldWrap = wrap, oldScroll = scroll, oldVi = vi;
		panel->dontSave = True;
		storeData(panel);
		assert(speed == (oldSpeed + 1) % 5 && align == !oldAlign && wrap == !oldWrap &&
		       scroll == !oldScroll && vi == !oldVi);
		roundtrip = WMReadPropListFromFile(path);
		assert(WMIsPropListEqualTo(saved, roundtrip));
		WMReleasePropList(roundtrip);
		WMReleasePropList(saved);
		assert(WMWritePropListToFile(source, path));
		WMRemoveNotificationObserver(panel);
		for (int i = 0; i < 3; i++)
			factoryDestroyers(panel->factory[i]);
		WMDestroyWidget(panel->menu);
		WMDestroyWidget(window);
		for (int i = 0; i < LastInfo; i++)
			if (panel->markerPix[i])
				WMReleasePixmap(panel->markerPix[i]);
		WMReleaseFont(panel->normalFont);
		WMReleaseFont(panel->boldFont);
		wfree(panel->menuPath);
		wfree(panel);
	}
	WMReleasePropList(source);
	WMReleasePropList(testIconPath);
#if defined(HAVE_GIO) && defined(USE_XPM)
	assert(unlink(iconFile) == 0);
	assert(unlink(themeFile) == 0);
	assert(unlink(configFile) == 0);
	assert(rmdir(themeDir) == 0);
	char *directory = g_path_get_dirname(themeDir);
	assert(rmdir(directory) == 0);
	g_free(directory);
	directory = g_path_get_dirname(themeFile);
	assert(rmdir(directory) == 0);
	g_free(directory);
	directory = g_build_filename(dataDir, "icons", NULL);
	assert(rmdir(directory) == 0);
	g_free(directory);
	assert(rmdir(dataDir) == 0);
	assert(rmdir(configDir) == 0);
	directory = g_path_get_dirname(configDir);
	assert(rmdir(directory) == 0);
	g_free(directory);
	g_free(themeDir);
	g_free(themeFile);
	g_free(iconFile);
	g_free(configDir);
	g_free(configFile);
	g_free(dataDir);
#endif
	assert(unlink(path) == 0);
	wfree(path);
	char defaults[sizeof(root) + 16];
	snprintf(defaults, sizeof(defaults), "%s/Defaults", root);
	assert(rmdir(defaults) == 0);
	assert(rmdir(root) == 0);
	puts("PASS: menu layouts, icon edits/clones, entry syntax and saved roundtrip at 11/24/32.");
	return 0;
}
