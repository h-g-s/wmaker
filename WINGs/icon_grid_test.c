#include "WINGsP.h"
#include <X11/keysym.h>
#include <strings.h>

#undef NDEBUG
#include <assert.h>

static int actions, lastAction, drawn;

static void drawItem(WMIconGrid *grid, int index, Drawable drawable,
		     WMRect *rect, Bool selected, void *data)
{
	(void)grid;
	(void)drawable;
	(void)selected;
	(void)data;
	assert(index >= 0 && index < 31);
	assert(rect->size.width > 0 && rect->size.height == 40);
	drawn++;
}

static void selected(WMIconGrid *grid, int index, void *data)
{
	(void)grid;
	(void)data;
	actions++;
	lastAction = index;
}

static int findPrefix(WMIconGrid *grid, const char *prefix, void *data)
{
	static const struct { int index; const char *name; } items[] = {
		{ 0, "Alpha" }, { 5, "Application" }, { 28, "Places" }, { 30, "Zebra" }
	};

	(void)grid;
	(void)data;
	for (unsigned int i = 0; i < sizeof(items) / sizeof(items[0]); i++)
		if (!strncasecmp(items[i].name, prefix, strlen(prefix)))
			return items[i].index;
	return -1;
}

static void modifiedKey(Display *display, WMWindow *window, KeySym symbol, unsigned int modifiers)
{
	XEvent event = { 0 };

	event.xkey.type = KeyPress;
	event.xkey.display = display;
	event.xkey.window = WMWidgetXID(window);
	event.xkey.keycode = XKeysymToKeycode(display, symbol);
	event.xkey.state = modifiers;
	assert(event.xkey.keycode);
	WMHandleEvent(&event);
}

static void key(Display *display, WMWindow *window, KeySym symbol)
{
	modifiedKey(display, window, symbol, 0);
}

static void expectKey(Display *display, WMWindow *window, WMIconGrid *grid, KeySym symbol, int expected)
{
	int before = actions;

	key(display, window, symbol);
	if (WMGetIconGridSelectedItem(grid) != expected)
		fprintf(stderr, "%s: expected %d, got %d\n", XKeysymToString(symbol), expected,
			WMGetIconGridSelectedItem(grid));
	assert(WMGetIconGridSelectedItem(grid) == expected);
	assert(actions == before + 1 && lastAction == expected);
}

int main(int argc, char **argv)
{
	Display *display;
	WMScreen *screen;
	WMWindow *window;
	WMIconGrid *grid;
	WMList *list;
	int first, last;

	if (!getenv("DISPLAY")) {
		puts("SKIP: icon_grid_test needs an X server");
		return 77;
	}
	WMInitializeApplication("icon_grid_test", &argc, argv);
	display = XOpenDisplay(NULL);
	assert(display);
	screen = WMCreateScreen(display, DefaultScreen(display));
	window = WMCreateWindow(screen, "iconGridTest");
	WMResizeWidget(window, 340, 200);
	grid = WMCreateIconGrid(window, 80, 40, drawItem, selected, NULL);
	list = WMGetIconGridList(grid);
	WMResizeWidget(list, 320, 164);
	WMSetIconGridItems(grid, 31, -1);
	WMRealizeWidget(window);
	WMMapSubwidgets(window);
	WMMapWidget(window);
	XSync(display, False);
	WMSetFocusToWidget(list);
	WMRedisplayWidget(list);
	assert(drawn > 0);
	assert(W_FocusedViewOfToplevel(W_VIEW(window)) == W_VIEW(list));

	expectKey(display, window, grid, XK_Down, 0);
	expectKey(display, window, grid, XK_Right, 1);
	expectKey(display, window, grid, XK_Up, 1);
	expectKey(display, window, grid, XK_Down, 4);
	expectKey(display, window, grid, XK_Page_Down, 16);
	expectKey(display, window, grid, XK_End, 30);
	WMGetIconGridVisibleRange(grid, &first, &last);
	assert(first <= 30 && last == 31 && first > 0);
	expectKey(display, window, grid, XK_Page_Up, 18);
	expectKey(display, window, grid, XK_Home, 0);
	WMGetIconGridVisibleRange(grid, &first, &last);
	assert(first == 0 && last >= 12);
	{
		XEvent event = { 0 };
		int before = actions;

		event.xbutton.type = ButtonRelease;
		event.xbutton.display = display;
		event.xbutton.window = WMWidgetXID(list);
		event.xbutton.button = Button1;
		event.xbutton.x = WMGetScrollerWidth(WMGetListScroller(list)) - 1 + 99 + 5;
		event.xbutton.y = 2 + 2 * 40 + 5;
		WMHandleEvent(&event);
		assert(WMGetIconGridSelectedItem(grid) == 7);
		assert(actions == before + 1 && lastAction == 7);
	}

	WMSelectIconGridItem(grid, 30);
	WMResizeWidget(list, 250, 84);
	WMGetIconGridVisibleRange(grid, &first, &last);
	assert(first <= 30 && last == 31 && first >= 26);
	expectKey(display, window, grid, XK_Up, 28);
	expectKey(display, window, grid, XK_Page_Up, 24);
	WMSetIconGridFindProc(grid, findPrefix);
	modifiedKey(display, window, XK_a, ShiftMask);
	assert(WMGetIconGridSelectedItem(grid) == 0 && lastAction == 0);
	expectKey(display, window, grid, XK_p, 5);
	key(display, window, XK_z);
	assert(WMGetIconGridSelectedItem(grid) == 5);
	expectKey(display, window, grid, XK_BackSpace, 5);
	wusleep(1100000);
	W_CheckTimerHandlers();
	expectKey(display, window, grid, XK_z, 30);
	WMGetIconGridVisibleRange(grid, &first, &last);
	assert(first <= 30 && last == 31);
	expectKey(display, window, grid, XK_Home, 0);
	expectKey(display, window, grid, XK_p, 28);
	WMSetIconGridItems(grid, 0, -1);
	key(display, window, XK_Down);
	assert(WMGetIconGridSelectedItem(grid) == -1);

	WMDestroyWidget(window);
	WMReleaseApplication();
	XCloseDisplay(display);
	puts("Icon grid navigation and scrolling tests passed");
	return 0;
}
