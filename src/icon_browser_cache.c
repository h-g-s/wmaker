#include "wconfig.h"
#include "WindowMaker.h"
#include "desktop_icons.h"
#include "icon_browser_cache.h"

#include <errno.h>
#include <string.h>
#include <sys/stat.h>

#define INDEX_STEP_ITEMS 128
#define THUMBNAIL_CACHE_LIMIT 256

struct WIconBrowserIndex {
	WIconCatalog *catalog;
	char *theme;
	WMHandlerID timer;
	int complete;
	int references;
};

typedef struct {
	WMScreen *screen;
	char *path;
	int size;
	struct stat state;
	WMPixmap *pixmap;
	unsigned long used;
} Thumbnail;

static WIconBrowserIndex *sharedIndex;
static WMArray *thumbnails;
static unsigned long thumbnailClock;

static void indexStep(void *data)
{
	WIconBrowserIndex *index = data;

	index->timer = NULL;
	index->complete = wIconCatalogStep(index->catalog, INDEX_STEP_ITEMS);
	if (!index->complete)
		index->timer = WMAddTimerHandler(5, indexStep, index);
}

void wIconBrowserIndexRelease(WIconBrowserIndex *index)
{
	if (--index->references)
		return;
	if (index->timer)
		WMDeleteTimerHandler(index->timer);
	wIconCatalogDestroy(index->catalog);
	wfree(index->theme);
	wfree(index);
}

static WIconBrowserIndex *createIndex(void)
{
	WIconBrowserIndex *index = wmalloc(sizeof(*index));
	char *paths = wstrdup(wPreferences.icon_path ? wPreferences.icon_path : "");
	char *path, *save = NULL;

	index->references = 1;
	index->catalog = wIconCatalogCreate();
	for (path = strtok_r(paths, ":", &save); path; path = strtok_r(NULL, ":", &save)) {
		char *expanded = wexpandpath(path);

		if (expanded) {
			wIconCatalogAddSource(index->catalog, expanded, "Other", 0);
			wfree(expanded);
		}
	}
	wfree(paths);
#ifdef HAVE_GIO
	if (wPreferences.use_gtk_icon_theme) {
		WMDesktopIcons *icons = wDesktopIconsCreate(NULL, wPreferences.icon_size, NULL, NULL);
		GPtrArray *directories = wDesktopIconsDirectoryInfo(icons);
		char *theme = wDesktopIconTheme();

		index->theme = wstrdup(theme);
		g_free(theme);
		for (unsigned int i = 0; i < directories->len; i++) {
			WMDesktopIconDirectory *directory = g_ptr_array_index(directories, i);

			wIconCatalogAddSource(index->catalog, directory->path, directory->context, 1);
		}
		g_ptr_array_unref(directories);
		directories = wDesktopIconsFallbackDirectories(icons);
		for (unsigned int i = 0; i < directories->len; i++) {
			const char *fallback = g_ptr_array_index(directories, i);
			WMArray *sources = wIconCatalogSources(index->catalog);
			int found = 0;

			for (int j = 0; j < WMGetArrayItemCount(sources); j++) {
				WIconSource *source = WMGetFromArray(sources, j);

				if (!strcmp(source->path, fallback)) {
					found = 1;
					break;
				}
			}
			if (!found)
				wIconCatalogAddSource(index->catalog, fallback, "Other", 0);
		}
		g_ptr_array_unref(directories);
		wDesktopIconsDestroy(icons);
	}
#endif
	return index;
}

WIconBrowserIndex *wIconBrowserIndexAcquire(void)
{
	WIconBrowserIndex *candidate = createIndex();

	if (sharedIndex && ((!candidate->theme && !sharedIndex->theme) ||
			    (candidate->theme && sharedIndex->theme && !strcmp(candidate->theme, sharedIndex->theme))) &&
	    wIconCatalogSameSources(candidate->catalog, sharedIndex->catalog)) {
		wIconBrowserIndexRelease(candidate);
	} else {
		if (sharedIndex)
			wIconBrowserIndexRelease(sharedIndex);
		sharedIndex = candidate;
		sharedIndex->timer = WMAddTimerHandler(1, indexStep, sharedIndex);
	}
	sharedIndex->references++;
	return sharedIndex;
}

WIconCatalog *wIconBrowserIndexCatalog(WIconBrowserIndex *index)
{
	return index->catalog;
}

int wIconBrowserIndexComplete(WIconBrowserIndex *index)
{
	return index->complete;
}

static void preload(void *data)
{
	WIconBrowserIndex *index;

	(void)data;
	index = wIconBrowserIndexAcquire();
	wIconBrowserIndexRelease(index);
}

void wIconBrowserSchedulePreload(void)
{
	WMAddTimerHandler(1500, preload, NULL);
}

static int sameFile(const struct stat *a, const struct stat *b)
{
	return a->st_dev == b->st_dev && a->st_ino == b->st_ino && a->st_size == b->st_size &&
	       a->st_mode == b->st_mode && a->st_mtime == b->st_mtime && a->st_ctime == b->st_ctime
#ifdef HAVE_STRUCT_STAT_ST_MTIM_TV_NSEC
	       && a->st_mtim.tv_nsec == b->st_mtim.tv_nsec
#elif defined(HAVE_STRUCT_STAT_ST_MTIMESPEC_TV_NSEC)
	       && a->st_mtimespec.tv_nsec == b->st_mtimespec.tv_nsec
#endif
#ifdef HAVE_STRUCT_STAT_ST_CTIM_TV_NSEC
	       && a->st_ctim.tv_nsec == b->st_ctim.tv_nsec
#elif defined(HAVE_STRUCT_STAT_ST_CTIMESPEC_TV_NSEC)
	       && a->st_ctimespec.tv_nsec == b->st_ctimespec.tv_nsec
#endif
	       ;
}

static void freeThumbnail(void *data)
{
	Thumbnail *thumbnail = data;

	if (thumbnail->pixmap)
		WMReleasePixmap(thumbnail->pixmap);
	wfree(thumbnail->path);
	wfree(thumbnail);
}

int wIconBrowserThumbnail(WMScreen *screen, const char *path, int size, int load, WMPixmap **pixmap)
{
	struct stat state;
	Thumbnail *entry = NULL;
	int oldest = 0;

	*pixmap = NULL;
	if (stat(path, &state) != 0)
		return 1;
	if (!thumbnails)
		thumbnails = WMCreateArrayWithDestructor(THUMBNAIL_CACHE_LIMIT, freeThumbnail);
	for (int i = 0; i < WMGetArrayItemCount(thumbnails); i++) {
		Thumbnail *candidate = WMGetFromArray(thumbnails, i);
		Thumbnail *old = WMGetFromArray(thumbnails, oldest);

		if (candidate->used < old->used)
			oldest = i;
		if (candidate->screen == screen && candidate->size == size && !strcmp(candidate->path, path)) {
			if (sameFile(&candidate->state, &state))
				entry = candidate;
			else
				WMDeleteFromArray(thumbnails, i);
			break;
		}
	}
	if (!entry && !load)
		return 0;
	if (!entry) {
		RImage *image, *scaled;

		if (WMGetArrayItemCount(thumbnails) >= THUMBNAIL_CACHE_LIMIT)
			WMDeleteFromArray(thumbnails, oldest);
		entry = wmalloc(sizeof(*entry));
		entry->screen = screen;
		entry->path = wstrdup(path);
		entry->size = size;
		entry->state = state;
		image = RLoadImage(WMScreenRContext(screen), path, 0);
		if (image) {
			int largest = WMAX(image->width, image->height);
			int width = WMAX(1, (long)image->width * WMIN(size, largest) / largest);
			int height = WMAX(1, (long)image->height * WMIN(size, largest) / largest);

			scaled = image->format == RRGBAFormat ?
				RScaleImage(image, width, height) : RSmoothScaleImage(image, width, height);
			if (scaled) {
				entry->pixmap = WMCreatePixmapFromRImage(screen, scaled, 127);
				RReleaseImage(scaled);
			}
			RReleaseImage(image);
		}
		WMAddToArray(thumbnails, entry);
	}
	entry->used = ++thumbnailClock;
	*pixmap = entry->pixmap;
	return 1;
}
