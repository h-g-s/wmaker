/* FontSimple.c- simplified font configuration panel
 *
 *  WPrefs - Window Maker Preferences Program
 *
 *  Copyright (c) 1998-2004 Alfredo K. Kojima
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

#include "WPrefs.h"
#include "PanelLayout.h"
#include <unistd.h>
#include <fontconfig/fontconfig.h>
#include <math.h>
#include <X11/keysym.h>
#include <X11/Xft/Xft.h>

/* workaround for older fontconfig, that doesn't define these constants */
#ifndef FC_WEIGHT_NORMAL
/* Weights */
# define FC_WEIGHT_THIN              10
# define FC_WEIGHT_EXTRALIGHT        40
# define FC_WEIGHT_ULTRALIGHT        FC_WEIGHT_EXTRALIGHT
# define FC_WEIGHT_REGULAR           80
# define FC_WEIGHT_NORMAL            FC_WEIGHT_REGULAR
# define FC_WEIGHT_SEMIBOLD          FC_WEIGHT_DEMIBOLD
# define FC_WEIGHT_EXTRABOLD         205
# define FC_WEIGHT_ULTRABOLD         FC_WEIGHT_EXTRABOLD
# define FC_WEIGHT_HEAVY             FC_WEIGHT_BLACK
/* Widths */
# define FC_WIDTH                    "width"
# define FC_WIDTH_ULTRACONDENSED     50
# define FC_WIDTH_EXTRACONDENSED     63
# define FC_WIDTH_CONDENSED          75
# define FC_WIDTH_SEMICONDENSED      87
# define FC_WIDTH_NORMAL             100
# define FC_WIDTH_SEMIEXPANDED       113
# define FC_WIDTH_EXPANDED           125
# define FC_WIDTH_EXTRAEXPANDED      150
# define FC_WIDTH_ULTRAEXPANDED      200
#endif

#define FONT_OPTION_COUNT 8
#define PREVIEW_CACHE_SIZE 64

typedef struct {
	int weight;
	int width;
	int slant;
} FontStyle;

typedef struct {
	char *name;
	int stylen;
	FontStyle *styles;
} FontFamily;

typedef struct {
	int familyn;
	FontFamily *families;
} FontList;

typedef struct _Panel _Panel;

typedef struct {
	_Panel *panel;
	WMButton *family;
	WMPopUpButton *style;
	WMPopUpButton *size;
	char *name;
	int familyIndex;
} FontRow;

typedef struct {
	int family, weight, width, slant;
	double size;
	unsigned long used;
	WMFont *font;
	Pixmap normal, selected;
	unsigned int imageWidth, imageHeight;
} PreviewEntry;

typedef struct _Panel {
	WMBox *box;
	char *sectionName;

	char *description;

	CallbackRec callbacks;

	WMWidget *parent;

	FontList *fonts;
	FontRow rows[FONT_OPTION_COUNT];
	struct {
		int widgetClass;
		WMView *view;
	} popup;
	WMList *familyList;
	FontRow *activeRow;
	FontStyle popupStyle;
	WMWidget *pressed;
	Bool pointerGrabbed, keyboardGrabbed;
	PreviewEntry previewCache[PREVIEW_CACHE_SIZE];
	unsigned long previewClock;
	int previewSize;
} _Panel;

#define ICON_FILE	"fonts"

static const struct {
	const char *option;
	const char *label;
} fontOptions[] = {
	{ "WindowTitleFont", N_("Window Title") },
	{ "MenuTitleFont", N_("Menu Title") },
	{ "MenuTextFont", N_("Menu Text") },
	{ "IconTitleFont", N_("Icon Title") },
	{ "ClipTitleFont", N_("Clip Title") },
	{ "LargeDisplayFont", N_("Desktop Caption") },
	{ "SystemFont", N_("System Font") },
	{ "BoldSystemFont", N_("Bold System Font")}
};

_Static_assert(wlengthof_nocheck(fontOptions) == FONT_OPTION_COUNT, "font option count mismatch");

static const char *standardSizes[] = {
	"6",
	"8",
	"9",
	"10",
	"11",
	"12",
	"13",
	"14",
	"15",
	"16",
	"18",
	"20",
	"22",
	"24",
	"28",
	"32",
	"36",
	"48",
	"64",
	"72",
	NULL
};

static const struct {
	int weight;
	const char *name;
} fontWeights[] = {
	{ FC_WEIGHT_THIN, "Thin" },
	{ FC_WEIGHT_EXTRALIGHT, "ExtraLight" },
	{ FC_WEIGHT_LIGHT, "Light" },
	{ FC_WEIGHT_NORMAL, "Normal" },
	{ FC_WEIGHT_MEDIUM, "" },
	{ FC_WEIGHT_DEMIBOLD, "DemiBold" },
	{ FC_WEIGHT_BOLD, "Bold" },
	{ FC_WEIGHT_EXTRABOLD, "ExtraBold" },
	{ FC_WEIGHT_BLACK, "Black" }
};

static const struct {
	int slant;
	const char *name;
} fontSlants[] = {
	{ FC_SLANT_ROMAN, "" },
	{ FC_SLANT_ITALIC, "Italic" },
	{ FC_SLANT_OBLIQUE, "Oblique" }
};

static const struct {
	int width;
	const char *name;
} fontWidths[] = {
	{ FC_WIDTH_ULTRACONDENSED, "UltraCondensed" },
	{ FC_WIDTH_EXTRACONDENSED, "ExtraCondensed" },
	{ FC_WIDTH_CONDENSED, "Condensed" },
	{ FC_WIDTH_SEMICONDENSED, "SemiCondensed" },
	{ FC_WIDTH_NORMAL, "" },
	{ FC_WIDTH_SEMIEXPANDED, "SemiExpanded" },
	{ FC_WIDTH_EXPANDED, "Expanded" },
	{ FC_WIDTH_EXTRAEXPANDED, "ExtraExpanded" },
	{ FC_WIDTH_ULTRAEXPANDED, "UltraExpanded" },
};

static int compare_family(const void *a, const void *b)
{
	FontFamily *fa = (FontFamily *) a;
	FontFamily *fb = (FontFamily *) b;
	return strcmp(fa->name, fb->name);
}

static int compare_styles(const void *a, const void *b)
{
	FontStyle *sa = (FontStyle *) a;
	FontStyle *sb = (FontStyle *) b;
	int compare;

	compare = sa->weight - sb->weight;
	if (compare != 0)
		return compare;
	compare = sa->slant - sb->slant;
	if (compare != 0)
		return compare;
	return (sa->width - sb->width);
}

static void addGenericFamily(FontList *fonts, const char *name)
{
	FontFamily *family = &fonts->families[fonts->familyn++];

	family->name = wstrdup(name);
	family->stylen = 4;
	family->styles = wmalloc(sizeof(FontStyle) * family->stylen);
	for (int i = 0; i < family->stylen; i++) {
		family->styles[i].weight = i < 2 ? FC_WEIGHT_NORMAL : FC_WEIGHT_BOLD;
		family->styles[i].slant = i % 2 ? FC_SLANT_ITALIC : FC_SLANT_ROMAN;
		family->styles[i].width = FC_WIDTH_NORMAL;
	}
}

static void lookup_available_fonts(_Panel * panel)
{
	FcPattern *pat = FcPatternCreate();
	FcObjectSet *os;
	FcFontSet *fonts;
	FontFamily *family;

	panel->fonts = wmalloc(sizeof(FontList));
	os = FcObjectSetBuild(FC_FAMILY, FC_WEIGHT, FC_WIDTH, FC_SLANT, NULL);

	fonts = FcFontList(0, pat, os);

	if (fonts) {
		int i;

		panel->fonts->families = wmalloc(sizeof(FontFamily) * (fonts->nfont + 3));

		for (i = 0; i < fonts->nfont; i++) {
			char *name;
			int weight, slant, width;
			int j, found;

			if (FcPatternGetString(fonts->fonts[i], FC_FAMILY, 0, (FcChar8 **) & name) !=
			    FcResultMatch)
				continue;

			if (FcPatternGetInteger(fonts->fonts[i], FC_WEIGHT, 0, &weight) != FcResultMatch)
				weight = FC_WEIGHT_MEDIUM;

			if (FcPatternGetInteger(fonts->fonts[i], FC_WIDTH, 0, &width) != FcResultMatch)
				width = FC_WIDTH_NORMAL;

			if (FcPatternGetInteger(fonts->fonts[i], FC_SLANT, 0, &slant) != FcResultMatch)
				slant = FC_SLANT_ROMAN;

			found = -1;
			for (j = 0; j < panel->fonts->familyn && found < 0; j++)
				if (strcasecmp(panel->fonts->families[j].name, name) == 0)
					found = j;

			if (found < 0) {
				panel->fonts->families[panel->fonts->familyn++].name = wstrdup(name);
				family = panel->fonts->families + panel->fonts->familyn - 1;
				family->stylen = 0;
				family->styles = NULL;
			} else
				family = panel->fonts->families + found;

			family->stylen++;
			family->styles = wrealloc(family->styles, sizeof(FontStyle) * family->stylen);
			family->styles[family->stylen - 1].weight = weight;
			family->styles[family->stylen - 1].slant = slant;
			family->styles[family->stylen - 1].width = width;
		}
		qsort(panel->fonts->families, panel->fonts->familyn, sizeof(FontFamily), compare_family);

		for (i = 0; i < panel->fonts->familyn; i++) {
			qsort(panel->fonts->families[i].styles, panel->fonts->families[i].stylen,
			      sizeof(FontStyle), compare_styles);
		}

		FcFontSetDestroy(fonts);
	}
	if (os)
		FcObjectSetDestroy(os);
	if (pat)
		FcPatternDestroy(pat);
	if (!panel->fonts->families) {
		wwarning(_("could not enumerate available fonts"));
		panel->fonts->families = wmalloc(sizeof(FontFamily) * 3);
	}
	addGenericFamily(panel->fonts, "sans serif");
	addGenericFamily(panel->fonts, "serif");
	addGenericFamily(panel->fonts, "monospace");
}

static void styleName(const FontStyle *style, char *buffer)
{
	const char *weight = "", *slant = "", *width = "";

	for (int j = 0; j < wlengthof(fontWeights); j++)
		if (fontWeights[j].weight == style->weight)
			weight = fontWeights[j].name;
	for (int j = 0; j < wlengthof(fontWidths); j++)
		if (fontWidths[j].width == style->width)
			width = fontWidths[j].name;
	for (int j = 0; j < wlengthof(fontSlants); j++)
		if (fontSlants[j].slant == style->slant)
			slant = fontSlants[j].name;
	sprintf(buffer, "%s%s%s%s%s",
		weight, *weight ? " " : "", slant, (*slant || *weight) ? " " : "", width);
	if (!buffer[0])
		strcpy(buffer, "Roman");
}

static FcPattern *rowPattern(FontRow *row)
{
	FcPattern *pattern = row->name ? FcNameParse((FcChar8 *)row->name) : FcPatternCreate();

	if (!pattern)
		wwarning(_("could not parse font specification: %s"), row->name ? row->name : "");
	return pattern;
}

static void patternStyle(FcPattern *pattern, FontStyle *style)
{
	FcPattern *matched = NULL, *source = pattern;
	FcChar8 *namedStyle;

	if (FcPatternGetString(pattern, FC_STYLE, 0, &namedStyle) == FcResultMatch) {
		FcPattern *query = FcPatternDuplicate(pattern);

		if (query) {
			FcResult result;

			FcConfigSubstitute(NULL, query, FcMatchPattern);
			FcDefaultSubstitute(query);
			matched = FcFontMatch(NULL, query, &result);
			FcPatternDestroy(query);
		}
		if (matched)
			source = matched;
		else
			wwarning(_("could not resolve named font style: %s"), namedStyle);
	}
	if (FcPatternGetInteger(source, FC_WEIGHT, 0, &style->weight) != FcResultMatch)
		style->weight = FC_WEIGHT_NORMAL;
	if (FcPatternGetInteger(source, FC_WIDTH, 0, &style->width) != FcResultMatch)
		style->width = FC_WIDTH_NORMAL;
	if (FcPatternGetInteger(source, FC_SLANT, 0, &style->slant) != FcResultMatch)
		style->slant = FC_SLANT_ROMAN;
	if (matched)
		FcPatternDestroy(matched);
}

static void setPatternStyle(FcPattern *pattern, const FontStyle *style)
{
	FcPatternDel(pattern, FC_WEIGHT);
	FcPatternDel(pattern, FC_WIDTH);
	FcPatternDel(pattern, FC_SLANT);
	FcPatternDel(pattern, FC_STYLE);
	FcPatternAddInteger(pattern, FC_WEIGHT, style->weight);
	FcPatternAddInteger(pattern, FC_WIDTH, style->width);
	FcPatternAddInteger(pattern, FC_SLANT, style->slant);
}

static Bool savePattern(FontRow *row, FcPattern *pattern)
{
	char *name = (char *)FcNameUnparse(pattern);

	if (!name) {
		wwarning(_("could not serialize font specification"));
		return False;
	}
	wfree(row->name);
	row->name = name;
	return True;
}

static double effectivePixels(FcPattern *pattern)
{
	double size;

	if (FcPatternGetDouble(pattern, FC_PIXEL_SIZE, 0, &size) != FcResultMatch) {
		FcPattern *substituted = FcPatternDuplicate(pattern);

		if (!substituted) {
			wwarning(_("could not determine font size"));
			return 10;
		}
		FcDefaultSubstitute(substituted);
		if (FcPatternGetDouble(substituted, FC_PIXEL_SIZE, 0, &size) != FcResultMatch)
			size = 10;
		FcPatternDestroy(substituted);
	}
	return isfinite(size) ? size : 10;
}

static double previewPixels(FontRow *row, FcPattern *pattern)
{
	double size = effectivePixels(pattern);

	if (size < 6)
		return 6;
	if (size > row->panel->previewSize)
		return row->panel->previewSize;
	return size;
}

static void releasePreviewImages(WMScreen *screen, PreviewEntry *entry)
{
	if (entry->normal || entry->selected) {
		Drawable current = XftDrawDrawable(screen->xftdraw);

		if (current == entry->normal || current == entry->selected)
			XftDrawChange(screen->xftdraw, screen->rootWin);
		if (entry->normal)
			XFreePixmap(screen->display, entry->normal);
		if (entry->selected)
			XFreePixmap(screen->display, entry->selected);
	}
	entry->normal = entry->selected = None;
	entry->imageWidth = entry->imageHeight = 0;
}

/* The bounded cache holds only fonts and preview images which have been displayed. */
static PreviewEntry *previewEntry(FontRow *row, int familyIndex, FcPattern *pattern,
				  const FontStyle *resolvedStyle)
{
	_Panel *panel = row->panel;
	FontStyle style;
	PreviewEntry *entry = NULL;
	FcPattern *preview;
	WMFont *font;
	char *name;
	double size = previewPixels(row, pattern);

	if (resolvedStyle)
		style = *resolvedStyle;
	else
		patternStyle(pattern, &style);
	for (int i = 0; i < PREVIEW_CACHE_SIZE; i++) {
		PreviewEntry *candidate = &panel->previewCache[i];

		if (candidate->font && candidate->family == familyIndex && candidate->size == size &&
		    candidate->weight == style.weight && candidate->width == style.width &&
		    candidate->slant == style.slant) {
			candidate->used = ++panel->previewClock;
			return candidate;
		}
		if (!entry || !candidate->font || (entry->font && candidate->used < entry->used))
			entry = candidate;
	}
	preview = FcPatternCreate();
	if (!preview) {
		wwarning(_("could not create font preview"));
		return NULL;
	}
	FcPatternAddString(preview, FC_FAMILY, (FcChar8 *)panel->fonts->families[familyIndex].name);
	setPatternStyle(preview, &style);
	FcPatternAddDouble(preview, FC_PIXEL_SIZE, size);
	name = (char *)FcNameUnparse(preview);
	FcPatternDestroy(preview);
	if (!name) {
		wwarning(_("could not serialize font preview"));
		return NULL;
	}
	font = WMCreateFont(WMWidgetScreen(panel->box), name);
	if (!font)
		wwarning(_("could not load font: %s"), name);
	FcStrFree((FcChar8 *)name);
	if (!font)
		return NULL;
	if (entry->font) {
		releasePreviewImages(WMWidgetScreen(panel->box), entry);
		WMReleaseFont(entry->font);
	}
	entry->family = familyIndex;
	entry->weight = style.weight;
	entry->width = style.width;
	entry->slant = style.slant;
	entry->size = size;
	entry->font = font;
	entry->used = ++panel->previewClock;
	return entry;
}

static WMFont *previewFont(FontRow *row, int familyIndex, FcPattern *pattern)
{
	PreviewEntry *entry = previewEntry(row, familyIndex, pattern, NULL);

	return entry ? entry->font : NULL;
}

static void updateFamilyButton(FontRow *row)
{
	FcPattern *pattern = rowPattern(row);
	WMFont *font = NULL;
	char *family = NULL;

	if (pattern)
		FcPatternGetString(pattern, FC_FAMILY, 0, (FcChar8 **)&family);
	WMSetButtonText(row->family, family ? family : _("(not set)"));
	if (pattern && row->familyIndex >= 0)
		font = previewFont(row, row->familyIndex, pattern);
	if (font) {
		WMRetainFont(font);
	} else if (pattern && family) {
		FcPattern *preview = FcPatternDuplicate(pattern);

		if (preview) {
			char *name;

			FcPatternDel(preview, FC_PIXEL_SIZE);
			FcPatternAddDouble(preview, FC_PIXEL_SIZE, previewPixels(row, pattern));
			name = (char *)FcNameUnparse(preview);
			if (name) {
				font = WMCreateFont(WMWidgetScreen(row->family), name);
				if (!font)
					wwarning(_("could not load font: %s"), name);
				FcStrFree((FcChar8 *)name);
			}
			FcPatternDestroy(preview);
		} else
			wwarning(_("could not create font preview"));
	}
	if (!font)
		font = WMDefaultSystemFont(WMWidgetScreen(row->family));
	WMSetButtonFont(row->family, font);
	WMReleaseFont(font);
	if (pattern)
		FcPatternDestroy(pattern);
}

static void clearPopup(WMPopUpButton *popup)
{
	while (WMGetPopUpButtonNumberOfItems(popup))
		WMRemovePopUpButtonItem(popup, WMGetPopUpButtonNumberOfItems(popup) - 1);
}

static void updateStyles(FontRow *row, FcPattern *pattern)
{
	FontStyle current;
	FontFamily *family;
	int closest = 0;
	long long distance = 0;

	clearPopup(row->style);
	if (row->familyIndex < 0) {
		WMSetPopUpButtonText(row->style, _("(unavailable)"));
		WMSetPopUpButtonEnabled(row->style, False);
		return;
	}
	family = &row->panel->fonts->families[row->familyIndex];
	patternStyle(pattern, &current);
	for (int i = 0; i < family->stylen; i++) {
		FontStyle *style = &family->styles[i];
		char text[1024];
		long long d;
		WMMenuItem *item;

		if (i && compare_styles(style, &family->styles[i - 1]) == 0)
			continue;
		styleName(style, text);
		item = WMAddPopUpButtonItem(row->style, text);
		WMSetMenuItemRepresentedObject(item, style);
		d = llabs((long long)style->weight - current.weight) * 65536 +
		    llabs((long long)style->slant - current.slant) * 256 +
		    llabs((long long)style->width - current.width);
		if (WMGetPopUpButtonNumberOfItems(row->style) == 1 || d < distance) {
			closest = WMGetPopUpButtonNumberOfItems(row->style) - 1;
			distance = d;
		}
	}
	WMSetPopUpButtonEnabled(row->style, family->stylen > 0);
	if (family->stylen)
		WMSetPopUpButtonSelectedItem(row->style, closest);
}

static void updateSizes(FontRow *row, FcPattern *pattern)
{
	double size = effectivePixels(pattern);
	int selected = -1;

	clearPopup(row->size);
	for (int i = 0; standardSizes[i]; i++) {
		WMAddPopUpButtonItem(row->size, standardSizes[i]);
		if (size == atoi(standardSizes[i]))
			selected = i;
	}
	if (selected < 0) {
		char text[64];

		snprintf(text, sizeof(text), "%.12g", size);
		WMAddPopUpButtonItem(row->size, text);
		selected = WMGetPopUpButtonNumberOfItems(row->size) - 1;
	}
	WMSetPopUpButtonSelectedItem(row->size, selected);
}

static void syncRow(FontRow *row)
{
	FcPattern *pattern = rowPattern(row);
	char *name = NULL;

	row->familyIndex = -1;
	if (!pattern)
		return;
	if (FcPatternGetString(pattern, FC_FAMILY, 0, (FcChar8 **)&name) == FcResultMatch) {
		for (int i = 0; i < row->panel->fonts->familyn; i++) {
			const char *family = row->panel->fonts->families[i].name;
			Bool sansAlias = (strcasecmp(name, "sans") == 0 || strcasecmp(name, "sans-serif") == 0) &&
					 strcasecmp(family, "sans serif") == 0;

			if (strcasecmp(family, name) == 0 || sansAlias) {
				row->familyIndex = i;
				break;
			}
		}
	}
	updateStyles(row, pattern);
	updateSizes(row, pattern);
	updateFamilyButton(row);
	FcPatternDestroy(pattern);
}

static void selectedStyleOrSize(WMWidget *widget, void *data)
{
	FontRow *row = data;
	FcPattern *pattern = rowPattern(row);
	int index;

	if (!pattern)
		return;
	if (widget == row->style) {
		WMMenuItem *item;
		FontStyle *style;

		index = WMGetPopUpButtonSelectedItem(row->style);
		item = index >= 0 ? WMGetPopUpButtonMenuItem(row->style, index) : NULL;
		style = item ? WMGetMenuItemRepresentedObject(item) : NULL;
		if (style)
			setPatternStyle(pattern, style);
	} else {
		const char *size;

		index = WMGetPopUpButtonSelectedItem(row->size);
		size = WMGetPopUpButtonItem(row->size, index);
		if (size) {
			FcPatternDel(pattern, FC_PIXEL_SIZE);
			FcPatternAddDouble(pattern, FC_PIXEL_SIZE, strtod(size, NULL));
		}
	}
	if (!savePattern(row, pattern)) {
		FcPatternDestroy(pattern);
		syncRow(row);
		return;
	}
	FcPatternDestroy(pattern);
	updateFamilyButton(row);
}

static void selectFamily(FontRow *row, int index)
{
	FcPattern *pattern;
	WMMenuItem *item;
	FontStyle *style;
	int selected;

	if (index < 0 || index >= row->panel->fonts->familyn || index == row->familyIndex)
		return;
	pattern = rowPattern(row);
	if (!pattern)
		return;
	row->familyIndex = index;
	FcPatternDel(pattern, FC_FAMILY);
	FcPatternAddString(pattern, FC_FAMILY, (FcChar8 *)row->panel->fonts->families[index].name);
	updateStyles(row, pattern);
	selected = WMGetPopUpButtonSelectedItem(row->style);
	item = selected >= 0 ? WMGetPopUpButtonMenuItem(row->style, selected) : NULL;
	style = item ? WMGetMenuItemRepresentedObject(item) : NULL;
	if (style)
		setPatternStyle(pattern, style);
	if (!savePattern(row, pattern)) {
		FcPatternDestroy(pattern);
		syncRow(row);
		return;
	}
	FcPatternDestroy(pattern);
	updateFamilyButton(row);
}

static void drawFamily(WMList *list, int index, Drawable drawable, char *text, int state, WMRect *rect)
{
	_Panel *panel = WMGetHangedData(list);
	FontRow *row = panel->activeRow;
	WMScreen *screen = WMWidgetScreen(list);
	PreviewEntry *entry = NULL;
	WMFont *font = NULL;
	FcPattern *pattern;
	Pixmap *cached;
	XRectangle clip;

	if (!row) {
		XFillRectangle(screen->display, drawable, WMColorGC(screen->gray),
			       rect->pos.x, rect->pos.y, rect->size.width, rect->size.height);
		return;
	}
	pattern = rowPattern(row);
	if (pattern) {
		entry = previewEntry(row, index, pattern, &panel->popupStyle);
		FcPatternDestroy(pattern);
	}
	if (entry) {
		font = entry->font;
		if (entry->imageWidth != rect->size.width || entry->imageHeight != rect->size.height)
			releasePreviewImages(screen, entry);
		entry->imageWidth = rect->size.width;
		entry->imageHeight = rect->size.height;
		cached = state & WLDSSelected ? &entry->selected : &entry->normal;
		if (*cached) {
			XCopyArea(screen->display, *cached, drawable, screen->copyGC, 0, 0,
				  entry->imageWidth, entry->imageHeight, rect->pos.x, rect->pos.y);
			return;
		}
		*cached = XCreatePixmap(screen->display, screen->rootWin,
					entry->imageWidth, entry->imageHeight, screen->depth);
	} else {
		cached = NULL;
	}
	if (!font)
		font = screen->normalFont;
	XFillRectangle(screen->display, cached ? *cached : drawable,
		       WMColorGC((state & WLDSSelected) ? screen->white : screen->gray),
		       cached ? 0 : rect->pos.x, cached ? 0 : rect->pos.y,
		       rect->size.width, rect->size.height);
	clip.x = (cached ? 0 : rect->pos.x) + 4;
	clip.y = cached ? 0 : rect->pos.y;
	clip.width = rect->size.width > 4 ? rect->size.width - 4 : 0;
	clip.height = rect->size.height;
	if (!clip.width) {
		if (cached)
			XCopyArea(screen->display, *cached, drawable, screen->copyGC, 0, 0,
				  rect->size.width, rect->size.height, rect->pos.x, rect->pos.y);
		return;
	}
	XftDrawChange(screen->xftdraw, cached ? *cached : drawable);
	XftDrawSetClipRectangles(screen->xftdraw, 0, 0, &clip, 1);
	WMDrawString(screen, cached ? *cached : drawable, screen->black, font, clip.x,
		     clip.y + ((int)rect->size.height - (int)WMFontHeight(font)) / 2,
		     text, strlen(text));
	XftDrawSetClip(screen->xftdraw, NULL);
	if (cached)
		XCopyArea(screen->display, *cached, drawable, screen->copyGC, 0, 0,
			  rect->size.width, rect->size.height, rect->pos.x, rect->pos.y);
}

static void closeFamilyPopup(_Panel *panel)
{
	FontRow *row = panel->activeRow;
	Display *display;

	if (!row)
		return;
	display = WMScreenDisplay(WMWidgetScreen(panel->box));
	panel->activeRow = NULL;
	panel->pressed = NULL;
	if (panel->pointerGrabbed)
		XUngrabPointer(display, CurrentTime);
	if (panel->keyboardGrabbed)
		XUngrabKeyboard(display, CurrentTime);
	panel->pointerGrabbed = panel->keyboardGrabbed = False;
	W_UnmapView(panel->popup.view);
	WMSetFocusToWidget(row->family);
}

static void familyListEvents(XEvent *event, void *data)
{
	_Panel *panel = data;

	if (!panel->activeRow)
		return;
	if (event->type == KeyPress) {
		KeySym key = XLookupKeysym(&event->xkey, 0);

		if ((key == XK_Tab || key == XK_ISO_Left_Tab) && !(event->xkey.state & ControlMask)) {
			FontRow *row = panel->activeRow;
			int selected = WMGetListSelectedItemRow(panel->familyList);
			Bool reverse = key == XK_ISO_Left_Tab || (event->xkey.state & ShiftMask);

			closeFamilyPopup(panel);
			if (selected >= 0 && selected != row->familyIndex)
				selectFamily(row, selected);
			W_MoveFocus(WMWidgetView(row->family), reverse);
		}
	} else if (event->type == ButtonPress && event->xbutton.button == Button1) {
		panel->pressed = panel->familyList;
	} else if (event->type == ButtonRelease && event->xbutton.button == Button1) {
		FontRow *row = panel->activeRow;
		int selected = WMGetListSelectedItemRow(panel->familyList);
		int x = event->xbutton.x, y = event->xbutton.y;

		panel->pressed = NULL;
		if (x > WMGetScrollerWidth(WMGetListScroller(panel->familyList)) &&
		    x < WMWidgetWidth(panel->familyList) && y >= 2 &&
		    y < WMWidgetHeight(panel->familyList) && selected >= 0 &&
		    WMGetListPosition(panel->familyList) + (y - 2) / WMGetListItemHeight(panel->familyList) <
		    WMGetListNumberOfRows(panel->familyList)) {
			closeFamilyPopup(panel);
			selectFamily(row, selected);
		}
	}
}

static void familyScrollerEvents(XEvent *event, void *data)
{
	_Panel *panel = data;

	if (event->type == ButtonPress && event->xbutton.button == Button1)
		panel->pressed = WMGetListScroller(panel->familyList);
	else if (event->type == ButtonRelease && event->xbutton.button == Button1)
		panel->pressed = NULL;
}

static void familyPopupEvents(XEvent *event, void *data)
{
	_Panel *panel = data;

	if (!panel->activeRow)
		return;
	if (event->type == ButtonPress || event->type == ButtonRelease) {
		if (event->type == ButtonRelease && panel->pressed) {
			XEvent release = *event;

			release.xbutton.window = W_VIEW(panel->pressed)->window;
			release.xbutton.x = release.xbutton.y = -10;
			WMHandleEvent(&release);
		}
		closeFamilyPopup(panel);
	} else if (event->type == KeyPress) {
		KeySym key = XLookupKeysym(&event->xkey, 0);

		if (key == XK_Escape) {
			closeFamilyPopup(panel);
		} else if (key == XK_Return || key == XK_KP_Enter) {
			FontRow *row = panel->activeRow;
			int selected = WMGetListSelectedItemRow(panel->familyList);

			closeFamilyPopup(panel);
			if (selected >= 0)
				selectFamily(row, selected);
		} else {
			XEvent forwarded = *event;

			if (W_FocusedViewOfToplevel(panel->popup.view) == WMWidgetView(panel->familyList))
				return;
			WMSetFocusToWidget(panel->familyList);
			forwarded.xkey.window = W_VIEW(panel->familyList)->window;
			WMHandleEvent(&forwarded);
		}
	}
}

static void openFamilyPopup(WMWidget *widget, void *data)
{
	FontRow *row = data;
	_Panel *panel = row->panel;
	WMScreen *screen = WMWidgetScreen(widget);
	Display *display = WMScreenDisplay(screen);
	Window child;
	int x, y, width, height, itemHeight;
	FcPattern *pattern;

	if (panel->activeRow)
		closeFamilyPopup(panel);
	pattern = rowPattern(row);
	if (!pattern)
		return;
	patternStyle(pattern, &panel->popupStyle);
	FcPatternDestroy(pattern);
	if (!panel->popup.view->flags.realized)
		W_RealizeView(panel->popup.view);
	itemHeight = WMGetListItemHeight(panel->familyList);
	width = WMIN(WMScreenWidth(screen), WMAX((int)WMWidgetWidth(widget), 250));
	height = WMIN(WMScreenHeight(screen), itemHeight * 12 + 4);
	XTranslateCoordinates(display, W_VIEW(widget)->window, screen->rootWin, 0, 0, &x, &y, &child);
	x = WMAX(0, WMIN(x, (int)WMScreenWidth(screen) - width));
	if (y + (int)WMWidgetHeight(widget) + height <= WMScreenHeight(screen))
		y += WMWidgetHeight(widget);
	else
		y = WMAX(0, y - height);
	W_MoveView(panel->popup.view, x, y);
	W_ResizeView(panel->popup.view, width, height);
	WMResizeWidget(panel->familyList, width, height);
	panel->activeRow = row;
	WMSelectListItem(panel->familyList, row->familyIndex);
	if (row->familyIndex >= 0)
		WMSetListPosition(panel->familyList, row->familyIndex);
	WMMapWidget(panel->familyList);
	W_MapView(panel->popup.view);
	XRaiseWindow(display, panel->popup.view->window);
	WMSetFocusToWidget(panel->familyList);
	if (XGrabPointer(display, panel->popup.view->window, True,
			 ButtonPressMask | ButtonReleaseMask, GrabModeAsync, GrabModeAsync,
			 None, None, CurrentTime) != GrabSuccess) {
		wwarning(_("could not grab pointer for font selection"));
		closeFamilyPopup(panel);
		return;
	}
	panel->pointerGrabbed = True;
	if (XGrabKeyboard(display, panel->popup.view->window, False,
			  GrabModeAsync, GrabModeAsync, CurrentTime) != GrabSuccess) {
		wwarning(_("could not grab keyboard for font selection"));
		closeFamilyPopup(panel);
	} else {
		panel->keyboardGrabbed = True;
	}
}

static void createFamilyPopup(_Panel *panel, int itemHeight)
{
	WMScreen *screen = WMWidgetScreen(panel->box);

	panel->popup.view = W_CreateUnmanagedTopView(screen);
	W_ResizeView(panel->popup.view, 1, 1);
	panel->familyList = WMCreateList((WMWidget *)&panel->popup);
	WMSetListAllowEmptySelection(panel->familyList, True);
	WMSetListUserDrawItemHeight(panel->familyList, itemHeight);
	WMSetListUserDrawProc(panel->familyList, drawFamily);
	WMHangData(panel->familyList, panel);
	for (int i = 0; i < panel->fonts->familyn; i++)
		WMAddListItem(panel->familyList, panel->fonts->families[i].name);
	WMCreateEventHandler(panel->popup.view, ButtonPressMask | ButtonReleaseMask | KeyPressMask,
			     familyPopupEvents, panel);
	WMCreateEventHandler(WMWidgetView(panel->familyList), ButtonPressMask | ButtonReleaseMask | KeyPressMask,
			     familyListEvents, panel);
	WMCreateEventHandler(WMWidgetView(WMGetListScroller(panel->familyList)),
			     ButtonPressMask | ButtonReleaseMask, familyScrollerEvents, panel);
}

static void showData(_Panel *panel)
{
	WMScreen *screen = WMWidgetScreen(panel->parent);

	for (int i = 0; i < FONT_OPTION_COUNT; i++) {
		FontRow *row = &panel->rows[i];
		char *name;

		if (strcmp(fontOptions[i].option, "SystemFont") == 0 ||
		    strcmp(fontOptions[i].option, "BoldSystemFont") == 0) {
			WMFont *font = i == 6 ? WMDefaultSystemFont(screen) : WMDefaultBoldSystemFont(screen);

			name = wstrdup(WMGetFontName(font));
			WMReleaseFont(font);
		} else {
			name = GetStringForKey(fontOptions[i].option);
			name = name ? wstrdup(name) : NULL;
		}
		wfree(row->name);
		row->name = name;
		syncRow(row);
	}
}

static void storeData(_Panel *panel)
{
	for (int i = 0; i < FONT_OPTION_COUNT; i++) {
		char *name = panel->rows[i].name;

		if (!name || !*name)
			continue;
		if (strcmp(fontOptions[i].option, "SystemFont") == 0 ||
		    strcmp(fontOptions[i].option, "BoldSystemFont") == 0) {
			char *path = wdefaultspathfordomain("WMGLOBAL");
			WMUserDefaults *defaults = WMGetDefaultsFromPath(path);

			wfree(path);
			WMSetUDStringForKey(defaults, name, fontOptions[i].option);
			WMSaveUserDefaults(defaults);
		} else {
			SetStringForKey(name, fontOptions[i].option);
		}
	}
}

static void createPanel(Panel *p)
{
	_Panel *panel = (_Panel *)p;
	WMScreen *screen = WMWidgetScreen(panel->parent);
	WMFont *font = WMDefaultSystemFont(screen);
	WMBox *columns[4], *table;
	const char *titles[] = { "", _("Family"), _("Style"), _("Size") };
	int widths[4], rowHeight, headerHeight;

	lookup_available_fonts(panel);
	panel->box = WPrefsCreatePanelBox(panel->parent);
	panel->previewSize = WMAX(24, WMFontHeight(font) * 3 / 4);
	rowHeight = WMAX(WMFontHeight(font) + 12, panel->previewSize * 3 / 2 + 8);
	headerHeight = WMFontHeight(font) + 8;
	widths[0] = 0;
	for (int i = 0; i < FONT_OPTION_COUNT; i++)
		widths[0] = WMAX(widths[0], WMWidthOfString(font, _(fontOptions[i].label),
							    strlen(_(fontOptions[i].label))) + 8);
	widths[1] = WMWidthOfString(font, "ABCDEFGHIJKLMNOPQRST", 20) + 30;
	widths[2] = WMWidthOfString(font, "ABCDEFGHIJKLMN", 14) + 30;
	widths[3] = WMWidthOfString(font, "000000", 6) + 30;

	table = WMCreateBox(panel->box);
	WMSetBoxHorizontal(table, True);
	for (int col = 0; col < 4; col++) {
		WMLabel *header;

		columns[col] = WMCreateBox(table);
		header = WMCreateLabel(columns[col]);
		WMSetLabelText(header, titles[col]);
		WMSetLabelTextAlignment(header, col ? WACenter : WALeft);
		WMPackBoxSubview(columns[col], header, wmksize(widths[col], headerHeight), False, 4);
	}
	for (int i = 0; i < FONT_OPTION_COUNT; i++) {
		FontRow *row = &panel->rows[i];
		WMLabel *label = WMCreateLabel(columns[0]);

		row->panel = panel;
		row->familyIndex = -1;
		WMSetLabelText(label, _(fontOptions[i].label));
		WMPackBoxSubview(columns[0], label, wmksize(widths[0], rowHeight), False, 4);

		row->family = WMCreateButton(columns[1], WBTMomentaryPush);
		WMSetButtonTextAlignment(row->family, WALeft);
		WMSetButtonImage(row->family, screen->popUpIndicator);
		WMSetButtonImagePosition(row->family, WIPRight);
		WMSetButtonAction(row->family, openFamilyPopup, row);
		WMPackBoxSubview(columns[1], row->family, wmksize(widths[1], rowHeight), False, 4);

		row->style = WMCreatePopUpButton(columns[2]);
		WMSetPopUpButtonAction(row->style, selectedStyleOrSize, row);
		WMPackBoxSubview(columns[2], row->style, wmksize(widths[2], rowHeight), False, 4);

		row->size = WMCreatePopUpButton(columns[3]);
		WMSetPopUpButtonAction(row->size, selectedStyleOrSize, row);
		WMPackBoxSubview(columns[3], row->size, wmksize(widths[3], rowHeight), False, 4);
	}
	for (int col = 0; col < 4; col++) {
		WMPackBoxSubview(table, columns[col], WMGetBoxMinimumSize(columns[col]), col == 1, col < 3 ? 8 : 0);
		WMMapSubwidgets(columns[col]);
	}
	WMPackBoxSubview(panel->box, table, WMGetBoxMinimumSize(table), False, 0);
	WMMapSubwidgets(table);
	WMMapSubwidgets(panel->box);
	createFamilyPopup(panel, rowHeight);
	WMRealizeWidget(panel->box);
	showData(panel);
	WMReleaseFont(font);
}

static void hidePanel(Panel *p)
{
	closeFamilyPopup((_Panel *)p);
}

static void prepareForClose(Panel *p)
{
	_Panel *panel = (_Panel *)p;

	closeFamilyPopup(panel);
	W_DestroyView(panel->popup.view);
	for (int i = 0; i < FONT_OPTION_COUNT; i++)
		wfree(panel->rows[i].name);
	for (int i = 0; i < PREVIEW_CACHE_SIZE; i++)
		if (panel->previewCache[i].font) {
			releasePreviewImages(WMWidgetScreen(panel->box), &panel->previewCache[i]);
			WMReleaseFont(panel->previewCache[i].font);
		}
	for (int i = 0; i < panel->fonts->familyn; i++) {
		wfree(panel->fonts->families[i].name);
		wfree(panel->fonts->families[i].styles);
	}
	wfree(panel->fonts->families);
	wfree(panel->fonts);
}

Panel *InitFontSimple(WMWidget *parent)
{
	_Panel *panel = wmalloc(sizeof(_Panel));

	panel->sectionName = _("Font Configuration");
	panel->description = _("Configure fonts for Window Maker titlebars, menus etc.");
	panel->parent = parent;
	panel->callbacks.createWidgets = createPanel;
	panel->callbacks.updateDomain = storeData;
	panel->callbacks.hidePanel = hidePanel;
	panel->callbacks.prepareForClose = prepareForClose;
	panel->callbacks.automaticLayout = True;
	AddSection(panel, ICON_FILE);
	return panel;
}
