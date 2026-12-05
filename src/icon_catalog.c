#include "wconfig.h"
#include "icon_catalog.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#ifdef HAVE_GIO
#include <glib.h>
#endif

struct WIconCatalog {
	WMArray *sources;
	WMArray *items;
	int sourceIndex;
	DIR *directory;
};

static void freeSource(void *data)
{
	WIconSource *source = data;

	wfree(source->path);
	wfree(source->category);
	wfree(source);
}

static void freeItem(void *data)
{
	WIconCatalogItem *item = data;

	wfree(item->name);
	wfree(item->stem);
	wfree(item->searchName);
	wfree(item);
}

WIconCatalog *wIconCatalogCreate(void)
{
	WIconCatalog *catalog = wmalloc(sizeof(*catalog));

	catalog->sources = WMCreateArrayWithDestructor(16, freeSource);
	catalog->items = WMCreateArrayWithDestructor(256, freeItem);
	return catalog;
}

void wIconCatalogAddSource(WIconCatalog *catalog, const char *path, const char *category, int themed)
{
	WIconSource *source = wmalloc(sizeof(*source));

	source->path = wstrdup(path);
	source->category = wstrdup(category && *category ? category : "Other");
	source->themed = themed;
	source->exists = stat(path, &source->state) == 0;
	WMAddToArray(catalog->sources, source);
}

int wIconCatalogCount(WIconCatalog *catalog)
{
	return WMGetArrayItemCount(catalog->items);
}

int wIconCatalogSameSources(WIconCatalog *left, WIconCatalog *right)
{
	if (WMGetArrayItemCount(left->sources) != WMGetArrayItemCount(right->sources))
		return 0;
	for (int i = 0; i < WMGetArrayItemCount(left->sources); i++) {
		WIconSource *a = WMGetFromArray(left->sources, i);
		WIconSource *b = WMGetFromArray(right->sources, i);

		if (strcmp(a->path, b->path) || strcmp(a->category, b->category) ||
		    a->themed != b->themed || a->exists != b->exists)
			return 0;
		if (a->exists &&
		    (a->state.st_dev != b->state.st_dev || a->state.st_ino != b->state.st_ino ||
		     a->state.st_size != b->state.st_size || a->state.st_mode != b->state.st_mode ||
		     a->state.st_mtime != b->state.st_mtime ||
		     a->state.st_ctime != b->state.st_ctime
#ifdef HAVE_STRUCT_STAT_ST_MTIM_TV_NSEC
		     || a->state.st_mtim.tv_nsec != b->state.st_mtim.tv_nsec
#elif defined(HAVE_STRUCT_STAT_ST_MTIMESPEC_TV_NSEC)
		     || a->state.st_mtimespec.tv_nsec != b->state.st_mtimespec.tv_nsec
#endif
#ifdef HAVE_STRUCT_STAT_ST_CTIM_TV_NSEC
		     || a->state.st_ctim.tv_nsec != b->state.st_ctim.tv_nsec
#elif defined(HAVE_STRUCT_STAT_ST_CTIMESPEC_TV_NSEC)
		     || a->state.st_ctimespec.tv_nsec != b->state.st_ctimespec.tv_nsec
#endif
		    ))
			return 0;
	}
	return 1;
}

WMArray *wIconCatalogSources(WIconCatalog *catalog)
{
	return catalog->sources;
}

static int themeExtension(const char *name)
{
	const char *extension = strrchr(name, '.');

	if (!extension)
		return 0;
	return !strcmp(extension, ".png") || !strcmp(extension, ".xpm")
#ifdef USE_MAGICK
		|| !strcmp(extension, ".svg")
#endif
		;
}

char *wIconCatalogFoldName(const char *text)
{
#ifdef HAVE_GIO
	if (g_utf8_validate(text, -1, NULL)) {
		char *folded = g_utf8_casefold(text, -1);
		char *result = wstrdup(folded);

		g_free(folded);
		return result;
	}
#endif
	char *result = wstrdup(text);

	for (unsigned char *p = (unsigned char *)result; *p; p++)
		*p = tolower(*p);
	return result;
}

int wIconCatalogStep(WIconCatalog *catalog, int budget)
{
	while (budget > 0 && catalog->sourceIndex < WMGetArrayItemCount(catalog->sources)) {
		WIconSource *source = WMGetFromArray(catalog->sources, catalog->sourceIndex);
		struct dirent *entry;
		struct stat st;
		char *path;
		size_t length;

		if (!catalog->directory) {
			catalog->directory = opendir(source->path);
			if (!catalog->directory) {
				if (errno != ENOENT && errno != ENOTDIR)
					wwarning(_("could not read icon directory \"%s\": %s"),
						 source->path, strerror(errno));
				catalog->sourceIndex++;
				budget--;
				continue;
			}
		}
		errno = 0;
		entry = readdir(catalog->directory);
		if (!entry) {
			if (errno)
				wwarning(_("could not read icon directory \"%s\": %s"),
					 source->path, strerror(errno));
			closedir(catalog->directory);
			catalog->directory = NULL;
			catalog->sourceIndex++;
			budget--;
			continue;
		}
		budget--;
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..") ||
		    (source->themed && (entry->d_name[0] == '.' || !themeExtension(entry->d_name))))
			continue;
		length = strlen(source->path) + strlen(entry->d_name) + 2;
		path = wmalloc(length);
		snprintf(path, length, "%s/%s", source->path, entry->d_name);
		if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
			WIconCatalogItem *item = wmalloc(sizeof(*item));
			char *extension;

			item->source = source;
			item->name = wstrdup(entry->d_name);
			item->stem = wstrdup(entry->d_name);
			item->searchName = wIconCatalogFoldName(entry->d_name);
			extension = source->themed ? strrchr(item->stem, '.') : NULL;
			if (extension)
				*extension = '\0';
			WMAddToArray(catalog->items, item);
		}
		wfree(path);
	}
	return catalog->sourceIndex >= WMGetArrayItemCount(catalog->sources);
}

static int compareItems(const void *a, const void *b)
{
	const WIconCatalogItem *left = *(WIconCatalogItem * const *)a;
	const WIconCatalogItem *right = *(WIconCatalogItem * const *)b;
	int order = strcasecmp(left->stem, right->stem);

	if (!order)
		order = strcmp(left->stem, right->stem);
	if (!order)
		order = strcmp(left->source->path, right->source->path);
	if (!order)
		order = strcmp(left->name, right->name);
	return order;
}

WMArray *wIconCatalogFilter(WIconCatalog *catalog, const WIconSource *source,
			    const char *query, WMHashTable *disabled)
{
	WMArray *results = WMCreateArray(256);
	WMHashTable *seen = WMCreateHashTable(WMStringHashCallbacks);
	char *folded = wIconCatalogFoldName(query);

	for (int i = 0; i < WMGetArrayItemCount(catalog->items); i++) {
		WIconCatalogItem *item = WMGetFromArray(catalog->items, i);

		if ((source && item->source != source) ||
		    (disabled && WMHashGet(disabled, item->source->category)) ||
		    !strstr(item->searchName, folded))
			continue;
		if (!source && item->source->themed) {
			if (WMHashGet(seen, item->stem))
				continue;
			WMHashInsert(seen, item->stem, item);
		}
		WMAddToArray(results, item);
	}
	WMFreeHashTable(seen);
	wfree(folded);
	WMSortArray(results, compareItems);
	return results;
}

void wIconCatalogDestroy(WIconCatalog *catalog)
{
	if (catalog->directory)
		closedir(catalog->directory);
	WMFreeArray(catalog->items);
	WMFreeArray(catalog->sources);
	wfree(catalog);
}
