pkgdir = $(libdir)/purple-$(PURPLE_MAJOR_VERSION)

EXTRA_DIST = Makefile.mingw README.md

AM_CPPFLAGS = \
	-I$(top_srcdir)/libpurple \
	-I$(top_builddir)/libpurple \
	$(GLIB_CFLAGS) \
	$(DEBUG_CFLAGS)

pkg_LTLIBRARIES = libdiscord.la
libdiscord_la_SOURCES = protocol.c
libdiscord_la_LDFLAGS = -module -avoid-version
libdiscord_la_LIBADD = $(GLIB_LIBS)
