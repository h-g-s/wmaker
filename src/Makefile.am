AUTOMAKE_OPTIONS =

BUILT_SOURCES = wconfig.h

bin_PROGRAMS = wmaker

EXTRA_DIST =

wmaker_SOURCES = 	\
	GNUstep.h \
	WindowMaker.h \
	actions.c \
	actions.h \
	appicon.c \
	appicon.h \
	application.c \
	application.h \
	appmenu.c \
	appmenu.h \
	autostart.c \
	autostart.h \
	balloon.c \
	balloon.h \
	client.c \
	client.h \
	colormap.c \
	colormap.h \
	cycling.c \
	cycling.h \
	def_pixmaps.h \
	defaults.c \
	defaults.h \
	dialog.c \
	dialog.h \
	dock.c \
	desktop_entry.c \
	desktop_entry.h \
	desktop_icons.c \
	desktop_icons.h \
	icon_search.c \
	icon_search.h \
	icon_catalog.c \
	icon_catalog.h \
	icon_browser_cache.c \
	icon_browser_cache.h \
	icon_chooser.c \
	icon_chooser.h \
	dockedapp.c \
	dockedapp.h \
	dock.h \
	event.c \
	event.h \
	extend_pixmaps.h \
	framewin.c \
	framewin.h \
	geomview.c \
	geomview.h \
	osdep.h \
	icon.c \
	icon.h \
	keybind.h \
	keytree.c \
	keytree.h \
	main.c \
	main.h \
	menu.c \
	menu.h \
	misc.h \
	monitor.c \
	monitor.h \
	moveres.c \
	pixmap.c \
	pixmap.h \
	placement.c \
	placement.h \
	preview_config.h \
	properties.c \
	properties.h \
	randr.c \
	randr.h \
	monitor_layout.c \
	monitor_layout.h \
	resources.c \
	resources.h \
	rootmenu.c \
	rootmenu.h \
	menuentry.h \
	applications_menu.h \
	screen.c \
	screen.h \
	session.h \
	session.c \
	shutdown.h \
	shutdown.c \
	snapshot.c \
	snapshot.h \
	switchpanel.c \
	switchpanel.h \
	stacking.c \
	stacking.h \
	startup.c \
	startup.h \
	superfluous.c \
	superfluous.h \
	switchmenu.c \
	switchmenu.h \
	texture.c \
	texture.h \
	usermenu.c \
	usermenu.h \
	xdnd.h \
	xinerama.h \
	xinerama.c \
	xmodifier.h \
	xutil.c \
	xutil.h \
	wconfig.h \
	wcore.c \
	wcore.h \
	wdefaults.c \
	wdefaults.h \
	window.c \
	window.h \
	winmenu.c \
	winmenu.h \
	winpreview.c \
	winpreview.h \
	winoverview.c \
	winoverview.h \
	winspector.h \
	winspector.c \
	wmspec.h \
	wmspec.c \
	workspace.c \
	workspace.h \
	wsmap.c \
	wsmap.h

if USE_DOCK_XDND
wmaker_SOURCES += xdnd.c
endif
if USE_MWM_HINTS
wmaker_SOURCES += motif.h motif.c
endif

if WM_OSDEP_BSD
wmaker_SOURCES += osdep_bsd.c
endif
if WM_OSDEP_DARWIN
wmaker_SOURCES += osdep_darwin.c
endif
if WM_OSDEP_LINUX
wmaker_SOURCES += osdep_linux.c
endif
if WM_OSDEP_GENERIC
wmaker_SOURCES += osdep_stub.c
endif

if USE_NESTED_FUNC
wmaker_SOURCES += misc.c \
	xmodifier.c
else
nodist_wmaker_SOURCES = misc.hack_nf.c \
	xmodifier.hack_nf.c

CLEANFILES = $(nodist_wmaker_SOURCES)

misc.hack_nf.c: misc.c $(top_srcdir)/script/nested-func-to-macro.sh
	$(AM_V_GEN)$(top_srcdir)/script/nested-func-to-macro.sh \
		$(srcdir)/misc.c -o $(builddir)/misc.hack_nf.c \
		-f "append_string" -f "append_modifier"

xmodifier.hack_nf.c: xmodifier.c $(top_srcdir)/script/nested-func-to-macro.sh
	$(AM_V_GEN)$(top_srcdir)/script/nested-func-to-macro.sh \
		$(srcdir)/xmodifier.c -o $(builddir)/xmodifier.hack_nf.c \
		-f "modwarn" -f "modbarf" -f "check_modifier" -f "store_modifier"
endif


AM_CFLAGS = @PANGO_CFLAGS@ @GIO_CFLAGS@

AM_CPPFLAGS = $(DFLAGS) \
	-I$(top_builddir)/wrlib \
	-I$(top_srcdir)/WINGs -I$(top_builddir)/WINGs \
	@HEADER_SEARCH_PATH@


wmaker_LDADD = \
	$(top_builddir)/WINGs/libWINGs.la\
	$(top_builddir)/WINGs/libWUtil.la\
	$(top_builddir)/wrlib/libwraster.la\
	@XLFLAGS@ \
	@LIBXRANDR@ \
	@LIBXCOMPOSITE@ \
	@LIBXINERAMA@ \
	@LIBXKBFILE@ \
	@XLIBS@ \
	@LIBM@ \
	@INTLIBS@
wmaker_LDADD += @GIO_LIBS@

######################################################################

# Create a 'silent rule' for our make check the same way automake does
AM_V_CHKOPTS = $(am__v_CHKOPTS_$(V))
am__v_CHKOPTS_  = $(am__v_CHKOPTS_$(AM_DEFAULT_VERBOSITY))
am__v_CHKOPTS_0 = @echo "  CHK      $@" ;
am__v_CHKOPTS_1 =

check_PROGRAMS = randr_hotplug_test winoverview_navigation_test autostart_name_test desktop_entry_test xdnd_quote_test icon_catalog_test
icon_catalog_test_SOURCES = icon_catalog_test.c icon_catalog.c icon_catalog.h
icon_catalog_test_LDADD = $(wmaker_LDADD)
xdnd_quote_test_SOURCES = xdnd_quote_test.c
xdnd_quote_test_LDADD = $(wmaker_LDADD)
desktop_entry_test_SOURCES = desktop_entry_test.c desktop_entry.c desktop_entry.h
desktop_entry_test_LDADD = $(wmaker_LDADD)
autostart_name_test_SOURCES = autostart_name_test.c
autostart_name_test_CFLAGS = $(AM_CFLAGS) -Wno-unused-parameter
autostart_name_test_LDADD = $(wmaker_LDADD)
randr_hotplug_test_SOURCES = randr_hotplug_test.c monitor_layout.c monitor_layout.h
randr_hotplug_test_CFLAGS = $(AM_CFLAGS) -Wno-unused-parameter
randr_hotplug_test_LDADD = $(wmaker_LDADD)

winoverview_navigation_test_SOURCES = winoverview_navigation_test.c
winoverview_navigation_test_CFLAGS = $(AM_CFLAGS) -Wno-unused-parameter
winoverview_navigation_test_LDADD = $(wmaker_LDADD)

check-local: defaults-callbacks-static defaults-callbacks-dynamic $(check_PROGRAMS) wmaker
	./randr_hotplug_test || test $$? -eq 77
	./winoverview_navigation_test
	./autostart_name_test
	./desktop_entry_test
	./xdnd_quote_test
	./icon_catalog_test
	$(MAKE) -C "$(top_builddir)/util" wmmenugen
	python3 "$(srcdir)/menu_icon_test.py" ./wmaker || test $$? -eq 77
	python3 "$(srcdir)/icon_chooser_test.py" ./wmaker || test $$? -eq 77
	python3 "$(srcdir)/desktop_dock_test.py" ./wmaker || test $$? -eq 77
	python3 "$(srcdir)/command_shortcuts_test.py" ./wmaker || test $$? -eq 77
	python3 "$(srcdir)/autostart_test.py" ./wmaker || test $$? -eq 77
	python3 "$(srcdir)/icon_preview_test.py" ./wmaker || test $$? -eq 77
	WM_TEST_NO_COMPOSITE=1 python3 "$(srcdir)/icon_preview_test.py" ./wmaker || test $$? -eq 77

EXTRA_DIST += menu_icon_test.py icon_chooser_test.py desktop_dock_test.py command_shortcuts_test.py autostart_test.py icon_preview_test.py

# Check that the callback functions used to load the configuration match
# the type of the variable where the value will be stored
defaults-callbacks-static:
	$(AM_V_CHKOPTS)$(top_srcdir)/script/check-wmaker-loaddef-callbacks.sh  \
		--source "$(srcdir)/defaults.c" --structure "staticOptionList"  \
		--field-value-ptr 4 --field-callback 5  \
		--struct-def "wPreferences=$(srcdir)/WindowMaker.h"  \
		--callback "getBool=char, getEnum=char, getInt=int"  \
		--callback "getModMask=int"

defaults-callbacks-dynamic:
	$(AM_V_CHKOPTS)$(top_srcdir)/script/check-wmaker-loaddef-callbacks.sh  \
		--source "$(srcdir)/defaults.c" --structure "optionList"  \
		--field-value-ptr 4 --field-callback 5  \
		--struct-def "wPreferences=$(srcdir)/WindowMaker.h"  \
		--callback "getBool=char, getEnum=char, getInt=int, getString=char*"  \
		--callback "getPathList=char*, getCoord=WCoord"
