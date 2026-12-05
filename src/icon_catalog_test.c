#include "wconfig.h"
#include "icon_catalog.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void touchFile(const char *dir, const char *name)
{
	char path[1024];
	FILE *file;

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	file = fopen(path, "w");
	assert(file);
	assert(fclose(file) == 0);
}

static void removeFile(const char *dir, const char *name)
{
	char path[1024];

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	assert(unlink(path) == 0);
}

int main(void)
{
	char root[] = "/tmp/wmaker-icon-catalog-XXXXXX";
	char manual[1024], apps[1024], places[1024];
	WIconCatalog *catalog, *same, *changed;
	WMArray *matches, *sources;
	WMHashTable *disabled;
	WIconSource *placesSource;
	int steps = 0;

	assert(mkdtemp(root));
	snprintf(manual, sizeof(manual), "%s/manual", root);
	snprintf(apps, sizeof(apps), "%s/apps", root);
	snprintf(places, sizeof(places), "%s/places", root);
	assert(mkdir(manual, 0700) == 0);
	assert(mkdir(apps, 0700) == 0);
	assert(mkdir(places, 0700) == 0);
	touchFile(manual, "Personal.xpm");
	touchFile(manual, ".hidden.xpm");
	touchFile(apps, "folder.png");
	touchFile(apps, "browser.png");
#ifdef HAVE_GIO
	touchFile(apps, "Stra\xc3\x9f" "e.png");
#endif
	touchFile(places, "folder.xpm");
	touchFile(places, "folder.icon");

	catalog = wIconCatalogCreate();
	same = wIconCatalogCreate();
	wIconCatalogAddSource(catalog, manual, NULL, 0);
	wIconCatalogAddSource(catalog, apps, "Applications", 1);
	wIconCatalogAddSource(catalog, places, "Places", 1);
	wIconCatalogAddSource(same, manual, NULL, 0);
	wIconCatalogAddSource(same, apps, "Applications", 1);
	wIconCatalogAddSource(same, places, "Places", 1);
	assert(wIconCatalogSameSources(catalog, same));
	while (!wIconCatalogStep(catalog, 1))
		steps++;
	assert(steps > 3);
#ifdef HAVE_GIO
	assert(wIconCatalogCount(catalog) == 6);
	matches = wIconCatalogFilter(catalog, NULL, "STRASSE", NULL);
	assert(WMGetArrayItemCount(matches) == 1);
	WMFreeArray(matches);
#else
	assert(wIconCatalogCount(catalog) == 5);
#endif
	matches = wIconCatalogFilter(catalog, NULL, "FOLDER", NULL);
	assert(WMGetArrayItemCount(matches) == 1);
	WMFreeArray(matches);
	disabled = WMCreateHashTable(WMStringHashCallbacks);
	WMHashInsert(disabled, "Applications", catalog);
	matches = wIconCatalogFilter(catalog, NULL, "folder", disabled);
	assert(WMGetArrayItemCount(matches) == 1);
	assert(!strcmp(((WIconCatalogItem *)WMGetFromArray(matches, 0))->source->category, "Places"));
	WMFreeArray(matches);
	WMHashInsert(disabled, "Places", catalog);
	matches = wIconCatalogFilter(catalog, NULL, "folder", disabled);
	assert(WMGetArrayItemCount(matches) == 0);
	WMFreeArray(matches);
	WMFreeHashTable(disabled);
	sources = wIconCatalogSources(catalog);
	placesSource = WMGetFromArray(sources, 2);
	matches = wIconCatalogFilter(catalog, placesSource, "", NULL);
	assert(WMGetArrayItemCount(matches) == 1);
	WMFreeArray(matches);
	matches = wIconCatalogFilter(catalog, NULL, "PERSONAL", NULL);
	assert(WMGetArrayItemCount(matches) == 1);
	WMFreeArray(matches);
	matches = wIconCatalogFilter(catalog, NULL, "HIDDEN", NULL);
	assert(WMGetArrayItemCount(matches) == 1);
	WMFreeArray(matches);
	touchFile(manual, "added.xpm");
	changed = wIconCatalogCreate();
	wIconCatalogAddSource(changed, manual, NULL, 0);
	wIconCatalogAddSource(changed, apps, "Applications", 1);
	wIconCatalogAddSource(changed, places, "Places", 1);
	assert(!wIconCatalogSameSources(catalog, changed));
	wIconCatalogDestroy(changed);
	wIconCatalogDestroy(same);
	wIconCatalogDestroy(catalog);
	removeFile(manual, "Personal.xpm");
	removeFile(manual, ".hidden.xpm");
	removeFile(manual, "added.xpm");
	removeFile(apps, "folder.png");
	removeFile(apps, "browser.png");
#ifdef HAVE_GIO
	removeFile(apps, "Stra\xc3\x9f" "e.png");
#endif
	removeFile(places, "folder.xpm");
	removeFile(places, "folder.icon");
	assert(rmdir(manual) == 0);
	assert(rmdir(apps) == 0);
	assert(rmdir(places) == 0);
	assert(rmdir(root) == 0);
	puts("Icon catalog filtering and invalidation tests passed");
	return 0;
}
