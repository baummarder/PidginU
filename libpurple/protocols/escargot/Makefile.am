EXTRA_DIST = Makefile.mingw README.md

pkgdir = $(libdir)/purple-$(PURPLE_MAJOR_VERSION)

AM_CFLAGS = $(st)

libescargot_la_LDFLAGS = -module -avoid-version

if STATIC_ESCARGOT

st = -DPURPLE_STATIC_PRPL
noinst_LTLIBRARIES = libescargot.la
libescargot_la_SOURCES = protocol.c
libescargot_la_CFLAGS = $(AM_CFLAGS)
libescargot_la_LIBADD = $(GLIB_LIBS)

else

st =
pkg_LTLIBRARIES = libescargot.la
libescargot_la_SOURCES = protocol.c
libescargot_la_LIBADD = $(GLIB_LIBS)

endif

AM_CPPFLAGS = \
	-I$(top_srcdir)/libpurple \
	-I$(top_builddir)/libpurple \
	$(GLIB_CFLAGS) \
	$(DEBUG_CFLAGS)
