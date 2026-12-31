pkgdir = $(libdir)/purple-$(PURPLE_MAJOR_VERSION)

EXTRA_DIST = Makefile.mingw README.md

AM_CPPFLAGS = \
	-I$(top_srcdir)/libpurple \
	-I$(top_builddir)/libpurple \
	$(GLIB_CFLAGS) \
	$(DEBUG_CFLAGS)

pkg_LTLIBRARIES = libsip_simple.la
libsip_simple_la_SOURCES = protocol.c
libsip_simple_la_LDFLAGS = -module -avoid-version
libsip_simple_la_LIBADD = $(GLIB_LIBS)
