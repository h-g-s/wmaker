#include "WINGsP.h"
#include <X11/keysym.h>

struct W_IconGrid {
	WMList *list;
	WMIconGridDrawProc *draw;
	WMIconGridAction *action;
	void *data;
	int tileWidth, tileHeight, columns, count, selected;
};

static int gridWidth(WMIconGrid *grid)
{
	return WMAX(1, (int)WMWidgetWidth(grid->list) -
		    WMGetScrollerWidth(WMGetListScroller(grid->list)) - 1);
}

static int visibleRows(WMIconGrid *grid)
{
	return WMAX(1, ((int)WMWidgetHeight(grid->list) - 4) / grid->tileHeight);
}

static void ensureVisible(WMIconGrid *grid)
{
	int row = grid->selected / grid->columns;
	int top = WMGetListPosition(grid->list);
	int rows = visibleRows(grid);

	if (row < top)
		WMSetListPosition(grid->list, row);
	else if (row >= top + rows)
		WMSetListPosition(grid->list, row - rows + 1);
}

static void rebuildRows(WMIconGrid *grid)
{
	int top = WMGetListPosition(grid->list);
	int rows;

	grid->columns = WMAX(1, gridWidth(grid) / grid->tileWidth);
	rows = (grid->count + grid->columns - 1) / grid->columns;
	WMClearList(grid->list);
	for (int i = 0; i < rows; i++)
		WMAddListItem(grid->list, "");
	WMSetListPosition(grid->list, top);
	if (grid->selected >= 0) {
		WMSelectListItem(grid->list, grid->selected / grid->columns);
		ensureVisible(grid);
	}
	WMRedisplayWidget(grid->list);
}

static void drawRow(WMList *list, int row, Drawable drawable, char *text, int state, WMRect *rect)
{
	WMIconGrid *grid = WMGetHangedData(list);
	int width = rect->size.width / grid->columns;

	(void)text;
	(void)state;
	XFillRectangle(WMScreenDisplay(WMWidgetScreen(list)), drawable,
		       WMColorGC(W_VIEW(list)->backColor), 0, 0,
		       rect->size.width, rect->size.height);
	for (int column = 0; column < grid->columns; column++) {
		int index = row * grid->columns + column;
		WMRect tile;

		if (index >= grid->count)
			break;
		tile = wmkrect(column * width, 0, width, rect->size.height);
		grid->draw(grid, index, drawable, &tile, index == grid->selected, grid->data);
	}
}

static void selectItem(WMIconGrid *grid, int index, Bool notify)
{
	if (index < 0 || index >= grid->count)
		return;
	grid->selected = index;
	WMSelectListItem(grid->list, index / grid->columns);
	ensureVisible(grid);
	WMRedisplayWidget(grid->list);
	if (notify && grid->action)
		grid->action(grid, index, grid->data);
}

static void handleGridEvent(XEvent *event, void *data)
{
	WMIconGrid *grid = data;
	int index = grid->selected;

	if (event->type == ButtonRelease && event->xbutton.button == Button1) {
		int offset = WMGetScrollerWidth(WMGetListScroller(grid->list)) - 1;
		int width = gridWidth(grid) / grid->columns;
		int column, row;

		if (event->xbutton.x < offset || event->xbutton.y < 2)
			return;
		column = (event->xbutton.x - offset) / WMAX(1, width);
		row = WMGetListPosition(grid->list) + (event->xbutton.y - 2) / grid->tileHeight;
		if (column < grid->columns)
			selectItem(grid, row * grid->columns + column, True);
	} else if (event->type == KeyPress && grid->count > 0 &&
		   !(event->xkey.state & (ControlMask | Mod1Mask))) {
		KeySym key = XLookupKeysym(&event->xkey, 0);

		if (index < 0)
			index = key == XK_End || key == XK_KP_End ? grid->count - 1 : 0;
		else switch (key) {
		case XK_Left: case XK_KP_Left: index--; break;
		case XK_Right: case XK_KP_Right: index++; break;
		case XK_Up: case XK_KP_Up:
			if (index >= grid->columns)
				index -= grid->columns;
			break;
		case XK_Down: case XK_KP_Down: index += grid->columns; break;
		case XK_Page_Up: case XK_KP_Page_Up:
			index = WMAX(index % grid->columns, index - grid->columns * visibleRows(grid));
			break;
		case XK_Page_Down: case XK_KP_Page_Down: index += grid->columns * visibleRows(grid); break;
		case XK_Home: case XK_KP_Home: index = 0; break;
		case XK_End: case XK_KP_End: index = grid->count - 1; break;
		default: return;
		}
		switch (key) {
		case XK_Left: case XK_KP_Left: case XK_Right: case XK_KP_Right:
		case XK_Up: case XK_KP_Up: case XK_Down: case XK_KP_Down:
		case XK_Page_Up: case XK_KP_Page_Up: case XK_Page_Down: case XK_KP_Page_Down:
		case XK_Home: case XK_KP_Home: case XK_End: case XK_KP_End:
			selectItem(grid, WMAX(0, WMIN(index, grid->count - 1)), True);
			break;
		default: break;
		}
	} else if (event->type == DestroyNotify) {
		WMRemoveNotificationObserver(grid);
		wfree(grid);
	}
}

static void resized(void *data, WMNotification *notification)
{
	WMIconGrid *grid = data;

	(void)notification;
	if (WMAX(1, gridWidth(grid) / grid->tileWidth) != grid->columns)
		rebuildRows(grid);
	if (grid->selected >= 0)
		ensureVisible(grid);
}

WMIconGrid *WMCreateIconGrid(WMWidget *parent, int tileWidth, int tileHeight,
			     WMIconGridDrawProc *draw, WMIconGridAction *action, void *data)
{
	WMIconGrid *grid;

	assert(tileWidth > 0 && tileHeight > 0 && tileHeight <= 32767 && draw);
	grid = wmalloc(sizeof(*grid));
	grid->list = WMCreateList(parent);
	grid->tileWidth = tileWidth;
	grid->tileHeight = tileHeight;
	grid->draw = draw;
	grid->action = action;
	grid->data = data;
	grid->selected = -1;
	grid->columns = 1;
	WMHangData(grid->list, grid);
	WMSetListUserDrawItemHeight(grid->list, tileHeight);
	WMSetListUserDrawProc(grid->list, drawRow);
	W_SetListUserHandlesNavigation(grid->list, True);
	WMCreateEventHandler(WMWidgetView(grid->list), ButtonReleaseMask | KeyPressMask | StructureNotifyMask,
			     handleGridEvent, grid);
	WMSetViewNotifySizeChanges(WMWidgetView(grid->list), True);
	WMAddNotificationObserver(resized, grid, WMViewSizeDidChangeNotification, WMWidgetView(grid->list));
	return grid;
}

WMList *WMGetIconGridList(WMIconGrid *grid)
{
	return grid->list;
}

void WMSetIconGridItems(WMIconGrid *grid, int count, int selected)
{
	assert(count >= 0 && selected >= -1 && selected < count);
	grid->count = count;
	grid->selected = selected;
	rebuildRows(grid);
}

void WMSelectIconGridItem(WMIconGrid *grid, int index)
{
	selectItem(grid, index, False);
}

int WMGetIconGridSelectedItem(WMIconGrid *grid)
{
	return grid->selected;
}

void WMGetIconGridVisibleRange(WMIconGrid *grid, int *first, int *last)
{
	*first = WMGetListPosition(grid->list) * grid->columns;
	*last = WMIN(grid->count, *first + (visibleRows(grid) + 1) * grid->columns);
}
