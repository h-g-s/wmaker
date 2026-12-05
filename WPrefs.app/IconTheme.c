/* GTK icon theme settings.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "WPrefs.h"
#include "IconTheme.h"
#include "../src/desktop_icons.h"

#ifdef HAVE_GIO
#include <errno.h>
#include <glib/gstdio.h>
#include <stdlib.h>

gboolean WPrefsSaveGTKIconTheme(const char *name, GError **error)
{
	static const char *versions[] = { "gtk-3.0", "gtk-4.0" };
	GKeyFile *settings[2] = { NULL, NULL };
	char *directories[2] = { NULL, NULL }, *paths[2] = { NULL, NULL };
	char *writePaths[2] = { NULL, NULL };
	gboolean success = FALSE;

	if (!wDesktopIconThemeValid(name)) {
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, _("Invalid icon theme name."));
		return FALSE;
	}
	for (unsigned int i = 0; i < G_N_ELEMENTS(versions); i++) {
		GError *readError = NULL;

		directories[i] = g_build_filename(g_get_user_config_dir(), versions[i], NULL);
		paths[i] = g_build_filename(directories[i], "settings.ini", NULL);
		settings[i] = g_key_file_new();
		if (!g_key_file_load_from_file(settings[i], paths[i],
					       G_KEY_FILE_KEEP_COMMENTS | G_KEY_FILE_KEEP_TRANSLATIONS, &readError)) {
			if (!g_error_matches(readError, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
				g_prefix_error(&readError, "%s: ", paths[i]);
				g_propagate_error(error, readError);
				goto done;
			}
			g_clear_error(&readError);
		}
		g_key_file_set_string(settings[i], "Settings", "gtk-icon-theme-name", name);
		if (g_file_test(paths[i], G_FILE_TEST_IS_SYMLINK)) {
			char *resolved = realpath(paths[i], NULL);

			if (!resolved) {
				int savedErrno = errno;

				g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(savedErrno),
					    "%s: %s", paths[i], g_strerror(savedErrno));
				goto done;
			}
			writePaths[i] = g_strdup(resolved);
			free(resolved);
		} else {
			writePaths[i] = g_strdup(paths[i]);
		}
	}
	for (unsigned int i = 0; i < G_N_ELEMENTS(versions); i++) {
		if (g_mkdir_with_parents(directories[i], 0700) < 0) {
			int savedErrno = errno;

			g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(savedErrno),
				    "%s: %s", directories[i], g_strerror(savedErrno));
			goto done;
		}
	}
	for (unsigned int i = 0; i < G_N_ELEMENTS(versions); i++) {
		if (!g_key_file_save_to_file(settings[i], writePaths[i], error)) {
			g_prefix_error(error, "%s: ", paths[i]);
			if (i > 0)
				g_prefix_error(error, _("Some GTK settings may already have been changed: "));
			goto done;
		}
	}
	success = TRUE;
done:
	for (unsigned int i = 0; i < G_N_ELEMENTS(versions); i++) {
		if (settings[i])
			g_key_file_unref(settings[i]);
		g_free(paths[i]);
		g_free(writePaths[i]);
		g_free(directories[i]);
	}
	return success;
}
#endif
