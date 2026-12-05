#include "wconfig.h"
#include <string.h>
#include <WINGs/WUtil.h>
#include "icon_search.h"
#include "desktop_icons.h"

char *FindImage(const char *paths, const char *file)
{
	const char *suffix;
	char *path = NULL;

	if (!file)
		return NULL;
	suffix = strrchr(file, ':');
	if (suffix) {
		char *base = wstrdup(file);

		base[suffix - file] = 0;
		path = wfindfile(paths, base);
		wfree(base);
	}
	if (!suffix || !path)
		path = wfindfile(paths, file);
	return path;
}

#ifdef HAVE_GIO
static void destroyLookup(gpointer data)
{
	wDesktopIconsDestroy(data);
}
#endif

char *wFindIcon(const char *paths, const char *file, int size, int useTheme)
{
	char *path = FindImage(paths, file);

#ifdef HAVE_GIO
	if (!path && useTheme && file && *file && !strchr(file, '/') && !strchr(file, ':')) {
		static GHashTable *lookups;
		static gint64 refreshed;
		gint64 now = g_get_monotonic_time();
		WMDesktopIcons *lookup;
		GIcon *icon;
		const char *result;
		char *name = g_strdup(file);
		char *extension = strrchr(name, '.');

		if (extension && (!strcmp(extension, ".png") || !strcmp(extension, ".xpm") ||
				  !strcmp(extension, ".svg")))
			*extension = '\0';
		if (!*name) {
			g_free(name);
			return NULL;
		}
		if (!lookups || now - refreshed >= 5 * G_USEC_PER_SEC) {
			if (lookups)
				g_hash_table_unref(lookups);
			lookups = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL,
							destroyLookup);
			refreshed = now;
		}
		lookup = g_hash_table_lookup(lookups, GINT_TO_POINTER(size));
		if (!lookup) {
			lookup = wDesktopIconsCreate(NULL, size, NULL, NULL);
			g_hash_table_insert(lookups, GINT_TO_POINTER(size), lookup);
		}
		icon = g_themed_icon_new(name);
		result = wDesktopIconsResolve(lookup, icon);
		if (result)
			path = wstrdup(result);
		g_object_unref(icon);
		g_free(name);
	}
#else
	(void)size;
	(void)useTheme;
#endif
	return path;
}

#ifdef HAVE_GIO
char *wThemeIconName(GPtrArray *directories, const char *directory, const char *file,
		     const char *paths, int size)
{
	char *name, *extension, *resolved;
	gboolean selectedTheme = FALSE, resolvedTheme = FALSE;

	if (!directories)
		return NULL;
	for (unsigned int i = 0; i < directories->len; i++)
		if (strcmp(directory, g_ptr_array_index(directories, i)) == 0) {
			selectedTheme = TRUE;
			break;
		}
	if (!selectedTheme)
		return NULL;
	name = wstrdup(file);
	extension = strrchr(name, '.');
	if (!extension || (strcmp(extension, ".png") && strcmp(extension, ".xpm") &&
			   strcmp(extension, ".svg"))) {
		wfree(name);
		return NULL;
	}
	*extension = '\0';
	resolved = wFindIcon(paths, name, size, 1);
	for (unsigned int i = 0; resolved && i < directories->len; i++) {
		const char *themeDir = g_ptr_array_index(directories, i);
		size_t length = strlen(themeDir);

		if (strncmp(resolved, themeDir, length) == 0 && resolved[length] == '/') {
			resolvedTheme = TRUE;
			break;
		}
	}
	wfree(resolved);
	if (!resolvedTheme) {
		wfree(name);
		return NULL;
	}
	return name;
}
#endif
