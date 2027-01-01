EXTRA_DIST = Makefile.mingw README.md

pkgdir = $(libdir)/purple-$(PURPLE_MAJOR_VERSION)

pkg_LTLIBRARIES = libescargot.la
libescargot_la_SOURCES = protocol.c
libescargot_la_LDFLAGS = -module -avoid-version
libescargot_la_LIBADD = $(GLIB_LIBS)

AM_CPPFLAGS = \
	-I$(top_srcdir)/libpurple \
	-I$(top_builddir)/libpurple \
	$(GLIB_CFLAGS) \
	$(DEBUG_CFLAGS)
