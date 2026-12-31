pkgdir = $(libdir)/purple-$(PURPLE_MAJOR_VERSION)

EXTRA_DIST = Makefile.mingw README.md

AM_CPPFLAGS = \
	-I$(top_srcdir)/libpurple \
	-I$(top_builddir)/libpurple \
	$(GLIB_CFLAGS) \
	$(DEBUG_CFLAGS)

pkg_LTLIBRARIES = libmatrix.la
libmatrix_la_SOURCES = protocol.c
libmatrix_la_LDFLAGS = -module -avoid-version
libmatrix_la_LIBADD = $(GLIB_LIBS)
