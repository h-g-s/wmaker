#ifndef WM_ICON_CATALOG_H
#define WM_ICON_CATALOG_H

#include <WINGs/WUtil.h>
#include <sys/stat.h>

typedef struct {
	char *path;
	char *category;
	int themed;
	int exists;
	struct stat state;
} WIconSource;

typedef struct {
	WIconSource *source;
	char *name;
	char *stem;
	char *searchName;
} WIconCatalogItem;

typedef struct WIconCatalog WIconCatalog;

WIconCatalog *wIconCatalogCreate(void);
void wIconCatalogAddSource(WIconCatalog *catalog, const char *path, const char *category, int themed);
WMArray *wIconCatalogSources(WIconCatalog *catalog);
int wIconCatalogStep(WIconCatalog *catalog, int budget);
int wIconCatalogCount(WIconCatalog *catalog);
int wIconCatalogSameSources(WIconCatalog *left, WIconCatalog *right);
char *wIconCatalogFoldName(const char *text);
WMArray *wIconCatalogFilter(WIconCatalog *catalog, const WIconSource *source,
			    const char *query, WMHashTable *disabled);
void wIconCatalogDestroy(WIconCatalog *catalog);

#endif
