#include "WPrefs.h"

#undef NDEBUG
#include <assert.h>

#include "Paths.c"

static WMPropList *domain;

#ifdef HAVE_GIO
#include <glib/gstdio.h>

static char *testRoot, *testConfig, *gtk3Path, *gtk4Path;
static const char *gtk3Original = "# GTK3 comment\n[Settings]\ngtk-icon-theme-name=Older\nother-setting=keep\n";
static const char *gtk4Original = "# GTK4 comment\n[Settings]\ngtk-icon-theme-name=MissingTheme\n";

static void writeContents(const char *path, const char *contents)
{
	GError *error = NULL;

	assert(g_file_set_contents(path, contents, -1, &error));
	assert(!error);
}

static int themeIndex(_Panel *panel, const char *name)
{
	for (unsigned int i = 0; i < panel->themeNames->len; i++)
		if (!strcmp(g_ptr_array_index(panel->themeNames, i), name))
			return i;
	return -1;
}

static void setupThemes(void)
{
	char *data, *empty, *iconRoot, *path, *directory;
	GError *error = NULL;

	testRoot = g_dir_make_tmp("wprefs-paths-test-XXXXXX", &error);
	assert(testRoot && !error);
	testConfig = g_build_filename(testRoot, "config", NULL);
	data = g_build_filename(testRoot, "data", NULL);
	empty = g_build_filename(testRoot, "empty", NULL);
	assert(g_setenv("HOME", testRoot, TRUE));
	assert(g_setenv("XDG_CONFIG_HOME", testConfig, TRUE));
	assert(g_setenv("XDG_DATA_HOME", data, TRUE));
	assert(g_setenv("XDG_DATA_DIRS", empty, TRUE));
	directory = g_build_filename(testConfig, "gtk-3.0", NULL);
	assert(g_mkdir_with_parents(directory, 0700) == 0);
	gtk3Path = g_build_filename(directory, "settings.ini", NULL);
	g_free(directory);
	directory = g_build_filename(testConfig, "gtk-4.0", NULL);
	assert(g_mkdir_with_parents(directory, 0700) == 0);
	gtk4Path = g_build_filename(directory, "settings.ini", NULL);
	g_free(directory);
	writeContents(gtk3Path, gtk3Original);
	writeContents(gtk4Path, gtk4Original);
	assert(g_chmod(gtk3Path, 0600) == 0);
	iconRoot = g_build_filename(data, "icons", NULL);
	for (int i = 0; i < 3; i++) {
		static const char *names[] = { "VisibleOne", "VisibleTwo", "HiddenTheme" };

		directory = g_build_filename(iconRoot, names[i], NULL);
		assert(g_mkdir_with_parents(directory, 0700) == 0);
		path = g_build_filename(directory, "index.theme", NULL);
		writeContents(path, i == 2 ? "[Icon Theme]\nName=Hidden\nHidden=true\n" :
					   "[Icon Theme]\nName=Visible\n");
		g_free(path);
		g_free(directory);
	}
	directory = g_build_filename(testRoot, ".icons", "LegacyTheme", NULL);
	assert(g_mkdir_with_parents(directory, 0700) == 0);
	path = g_build_filename(directory, "index.theme", NULL);
	writeContents(path, "[Icon Theme]\nName=Legacy\n");
	g_free(path);
	g_free(directory);
	for (int i = 0; i < 2; i++) {
		static const char *names[] = { "SystemTheme", "HiddenTheme" };

		directory = g_build_filename(empty, "icons", names[i], NULL);
		assert(g_mkdir_with_parents(directory, 0700) == 0);
		path = g_build_filename(directory, "index.theme", NULL);
		writeContents(path, "[Icon Theme]\nName=System\n");
		g_free(path);
		g_free(directory);
	}
	g_free(iconRoot);
	g_free(empty);
	g_free(data);
}

static void testSaveErrors(void)
{
	GError *error = NULL;
	char *before = NULL, *after = NULL;
	char *target = g_build_filename(testRoot, "gtk4-target.ini", NULL);

	assert(g_file_get_contents(gtk4Path, &before, NULL, &error));
	writeContents(target, before);
	g_free(before);
	before = NULL;
	assert(g_remove(gtk4Path) == 0);
	assert(symlink(target, gtk4Path) == 0);
	assert(WPrefsSaveGTKIconTheme("VisibleTwo", &error));
	assert(g_file_test(gtk4Path, G_FILE_TEST_IS_SYMLINK));
	assert(g_file_get_contents(target, &after, NULL, &error));
	assert(strstr(after, "gtk-icon-theme-name=VisibleTwo"));
	g_free(after);
	after = NULL;
	assert(g_remove(gtk4Path) == 0);
	assert(g_rename(target, gtk4Path) == 0);

	assert(g_file_get_contents(gtk3Path, &before, NULL, &error));
	assert(g_remove(gtk4Path) == 0);
	assert(symlink(target, gtk4Path) == 0);
	assert(!WPrefsSaveGTKIconTheme("VisibleTwo", &error));
	assert(error);
	g_clear_error(&error);
	assert(g_file_test(gtk4Path, G_FILE_TEST_IS_SYMLINK));
	assert(g_file_get_contents(gtk3Path, &after, NULL, &error));
	assert(!strcmp(before, after));
	g_free(after);
	after = NULL;
	assert(g_remove(gtk4Path) == 0);
	g_free(target);
	writeContents(gtk4Path, "[broken\n");
	assert(!WPrefsSaveGTKIconTheme("VisibleTwo", &error));
	assert(error);
	g_clear_error(&error);
	assert(g_file_get_contents(gtk3Path, &after, NULL, &error));
	assert(!strcmp(before, after));
	g_free(after);
	g_free(before);
	assert(!WPrefsSaveGTKIconTheme("../bad", &error));
	assert(error);
	g_clear_error(&error);
	assert(g_remove(gtk4Path) == 0);
	assert(WPrefsSaveGTKIconTheme("VisibleTwo", &error));
	assert(!error);
	assert(g_file_get_contents(gtk4Path, &after, NULL, &error));
	assert(strstr(after, "gtk-icon-theme-name=VisibleTwo"));
	g_free(after);
}

static void cleanupThemes(void)
{
	char *data = g_build_filename(testRoot, "data", "icons", NULL);
	char *directory, *path;

	for (int i = 0; i < 3; i++) {
		static const char *names[] = { "VisibleOne", "VisibleTwo", "HiddenTheme" };
		char *directory = g_build_filename(data, names[i], NULL);
		char *path = g_build_filename(directory, "index.theme", NULL);

		assert(g_remove(path) == 0);
		assert(g_rmdir(directory) == 0);
		g_free(path);
		g_free(directory);
	}
	assert(g_rmdir(data) == 0);
	g_free(data);
	data = g_build_filename(testRoot, "data", NULL);
	assert(g_rmdir(data) == 0);
	g_free(data);
	directory = g_build_filename(testRoot, ".icons", "LegacyTheme", NULL);
	path = g_build_filename(directory, "index.theme", NULL);
	assert(g_remove(path) == 0 && g_rmdir(directory) == 0);
	g_free(path);
	g_free(directory);
	directory = g_build_filename(testRoot, ".icons", NULL);
	assert(g_rmdir(directory) == 0);
	g_free(directory);
	for (int i = 0; i < 2; i++) {
		static const char *names[] = { "SystemTheme", "HiddenTheme" };

		directory = g_build_filename(testRoot, "empty", "icons", names[i], NULL);
		path = g_build_filename(directory, "index.theme", NULL);
		assert(g_remove(path) == 0 && g_rmdir(directory) == 0);
		g_free(path);
		g_free(directory);
	}
	directory = g_build_filename(testRoot, "empty", "icons", NULL);
	assert(g_rmdir(directory) == 0);
	g_free(directory);
	directory = g_build_filename(testRoot, "empty", NULL);
	assert(g_rmdir(directory) == 0);
	g_free(directory);
	assert(g_remove(gtk3Path) == 0 && g_remove(gtk4Path) == 0);
	data = g_build_filename(testConfig, "gtk-3.0", NULL);
	assert(g_rmdir(data) == 0);
	g_free(data);
	data = g_build_filename(testConfig, "gtk-4.0", NULL);
	assert(g_rmdir(data) == 0);
	g_free(data);
	assert(g_rmdir(testConfig) == 0);
	assert(g_rmdir(testRoot) == 0);
	g_free(testRoot);
	g_free(testConfig);
	g_free(gtk3Path);
	g_free(gtk4Path);
}
#endif

WMPropList *GetObjectForKey(const char *key)
{
	WMPropList *name = WMCreatePLString(key);
	WMPropList *value = WMGetFromPLDictionary(domain, name);

	WMReleasePropList(name);
	return value;
}

void SetObjectForKey(WMPropList *value, const char *key)
{
	WMPropList *name = WMCreatePLString(key);

	WMPutInPLDictionary(domain, name, value);
	WMReleasePropList(name);
}

#ifdef HAVE_GIO
Bool GetBoolForKey(const char *key)
{
	WMPropList *value = GetObjectForKey(key);

	return value && strcmp(WMGetFromPLString(value), "YES") == 0;
}

void SetBoolForKey(Bool value, const char *key)
{
	WMPropList *text = WMCreatePLString(value ? "YES" : "NO");

	SetObjectForKey(text, key);
	WMReleasePropList(text);
}
#endif

void AddSection(Panel *panel, const char *iconFile)
{
	(void)panel;
	(void)iconFile;
}

static void checkBounds(WMView *view)
{
	for (WMView *child = view->childrenList; child; child = child->nextSister) {
		assert(child->pos.x >= 0 && child->pos.y >= 0);
		assert(child->pos.x + child->size.width <= view->size.width);
		assert(child->pos.y + child->size.height <= view->size.height);
		if (child->self && WMWidgetClass(child->self) == WC_Button) {
			WMSize size = WMGetButtonPreferredSize(child->self);

			assert(size.width <= child->size.width && size.height <= child->size.height);
		}
		checkBounds(child);
	}
}

static void testRowDrawing(_Panel *panel)
{
	WMScreen *screen = WMWidgetScreen(panel->box);
	int height = WMGetListItemHeight(panel->icoL);
	Pixmap canvas = XCreatePixmap(screen->display, W_DRAWABLE(screen), 200, height, screen->depth);
	WMRect rect = wmkrect(0, 0, 200, height);
	RImage *image;
	int redPixels = 0;

	paintItem(panel->icoL, 0, canvas, "/missing/path", 1, &rect);
	image = RCreateImageFromDrawable(screen->rcontext, canvas, None);
	assert(image);
	for (int y = 0; y < image->height; y++)
		for (int x = 0; x < image->width; x++) {
			unsigned char *pixel = image->data + 3 * (y * image->width + x);

			if (pixel[0] > 150 && pixel[1] < 100 && pixel[2] < 100)
				redPixels++;
		}
	assert(redPixels > height);
	RReleaseImage(image);
	XFreePixmap(screen->display, canvas);
}

static void testPanel(WMScreen *screen)
{
	int sizes[] = { 11, 24, 32 };
	WMSize previous = { 0, 0 };

	for (int i = 0; i < 3; i++) {
		WMFont *font = WMSystemFontOfSize(screen, sizes[i]);
		WMWindow *window;
		_Panel *panel;
		WMPropList *array, *path;
		WMSize size;

		domain = WMCreatePLDictionary(NULL, NULL);
		path = WMCreatePLString("/");
		array = WMCreatePLArray(path, NULL);
		SetObjectForKey(array, "IconPath");
		SetObjectForKey(array, "PixmapPath");
		WMReleasePropList(path);
		WMReleasePropList(array);
		WMSetWidgetDefaultFont(screen, font);
		WMReleaseFont(font);
		window = WMCreateWindow(screen, "pathsTest");
		WMRealizeWidget(window);
		panel = (_Panel *)InitPaths(window);
		assert(panel->callbacks.automaticLayout);
		createPanel((Panel *)panel);
#ifdef HAVE_GIO
		assert(WMGetButtonSelected(panel->themeB));
		assert(themeIndex(panel, "VisibleOne") >= 0);
		assert(themeIndex(panel, "VisibleTwo") >= 0);
		assert(themeIndex(panel, "LegacyTheme") >= 0);
		assert(themeIndex(panel, "SystemTheme") >= 0);
		assert(themeIndex(panel, "HiddenTheme") < 0);
		assert(!strcmp(g_ptr_array_index(panel->themeNames, WMGetPopUpButtonSelectedItem(panel->themeP)),
			       "MissingTheme"));
		WMSetButtonSelected(panel->themeB, False);
#endif
		size = WMGetBoxMinimumSize(panel->box);
		assert(size.width > previous.width && size.height > previous.height);
		previous = size;
		WMResizeWidget(window, size.width + 4, size.height + 4);
		checkBounds(WMWidgetView(panel->box));
		assert(WMGetListItemHeight(panel->icoL) >= WMFontHeight(panel->font) + 4);
		assert(!WMGetListItem(panel->icoL, 0)->uflags);
		addPathToList(panel->icoL, 1, "/wmaker-test-directory-that-does-not-exist");
		assert(WMGetListItem(panel->icoL, 1)->uflags == 1);
		addPathToList(panel->icoL, 1, "/usr");
		WMSelectListItem(panel->icoL, 1);
		WMPerformButtonClick(panel->icorB);
		assert(WMGetListNumberOfRows(panel->icoL) == 2);
		assert(strcmp(WMGetListItem(panel->icoL, 1)->text,
			      "/wmaker-test-directory-that-does-not-exist") == 0);
		WMSelectTabViewItemAtIndex(panel->tabv, 1);
		assert(WMGetTabViewItemIdentifier(WMGetSelectedTabViewItem(panel->tabv)) == 1);
		addPathToList(panel->pixL, -1, "/usr");
		WMSelectListItem(panel->pixL, 0);
		WMPerformButtonClick(panel->pixrB);
		storeData(panel);
#ifdef HAVE_GIO
		assert(!GetBoolForKey("UseGTKIconTheme"));
		{
			char *contents = NULL;

			assert(g_file_get_contents(gtk3Path, &contents, NULL, NULL));
			assert(!strcmp(contents, gtk3Original));
			g_free(contents);
			if (i == 2) {
				char *selectedTheme;

				WMSetPopUpButtonSelectedItem(panel->themeP, themeIndex(panel, "VisibleOne"));
				assert(g_file_get_contents(gtk4Path, &contents, NULL, NULL));
				assert(!strcmp(contents, gtk4Original));
				g_free(contents);
				storeData(panel);
				selectedTheme = wDesktopIconTheme();
				assert(!strcmp(selectedTheme, "VisibleOne"));
				g_free(selectedTheme);
				assert(g_file_get_contents(gtk3Path, &contents, NULL, NULL));
				assert(strstr(contents, "# GTK3 comment"));
				assert(strstr(contents, "other-setting=keep"));
				assert(strstr(contents, "gtk-icon-theme-name=VisibleOne"));
				g_free(contents);
				{
					struct stat state;

					assert(g_stat(gtk3Path, &state) == 0);
					assert((state.st_mode & 0777) == 0600);
				}
				assert(g_file_get_contents(gtk4Path, &contents, NULL, NULL));
				assert(strstr(contents, "# GTK4 comment"));
				assert(strstr(contents, "gtk-icon-theme-name=VisibleOne"));
				g_free(contents);
			}
		}
#endif
		assert(WMGetPropListItemCount(GetObjectForKey("IconPath")) == 2);
		assert(strcmp(WMGetFromPLString(WMGetFromPLArray(GetObjectForKey("PixmapPath"), 0)), "/usr") == 0);
		WMSelectTabViewItemAtIndex(panel->tabv, 0);
		testRowDrawing(panel);
		{
			int height = WMWidgetHeight(panel->icoL);
			int width = WMWidgetWidth(panel->icoL);

			WMResizeWidget(window, size.width + 204, size.height + 204);
			assert(WMWidgetHeight(panel->icoL) > height && WMWidgetWidth(panel->icoL) > width);
			checkBounds(WMWidgetView(panel->box));
		}
		WMDestroyWidget(window);
		WMReleaseFont(panel->font);
		WMReleaseColor(panel->red);
		WMReleaseColor(panel->black);
		WMReleaseColor(panel->white);
		WMReleaseColor(panel->gray);
#ifdef HAVE_GIO
		g_ptr_array_unref(panel->themeNames);
		g_free(panel->currentTheme);
#endif
		wfree(panel);
		WMReleasePropList(domain);
	}
}

int main(int argc, char **argv)
{
	Display *display;
	WMScreen *screen;

	if (!getenv("DISPLAY")) {
		puts("SKIP: paths_test needs an X server");
		return 77;
	}
#ifdef HAVE_GIO
	setupThemes();
#endif
	WMInitializeApplication("paths_test", &argc, argv);
	display = XOpenDisplay(NULL);
	assert(display);
	screen = WMCreateScreen(display, DefaultScreen(display));
	assert(screen);
	testPanel(screen);
	WMReleaseApplication();
	XCloseDisplay(display);
#ifdef HAVE_GIO
	testSaveErrors();
	cleanupThemes();
#endif
	puts("Font-aware search path tests passed");
	return 0;
}
