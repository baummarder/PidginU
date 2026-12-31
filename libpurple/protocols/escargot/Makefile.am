EXTRA_DIST = Makefile.mingw README.md

AM_CPPFLAGS = -I$(top_srcdir)/libpurple -I$(top_builddir)/libpurple $(GLIB_CFLAGS) $(DEBUG_CFLAGS)
AM_CFLAGS = $(st)

if STATIC_ESCARGOT
st = -DPURPLE_STATIC_PRPL
noinst_LTLIBRARIES = libescargot.la
else
st =
pkg_LTLIBRARIES = libescargot.la
endif

libescargot_la_SOURCES = protocol.c
libescargot_la_LDFLAGS = -module -avoid-version
libescargot_la_LIBADD = $(GLIB_LIBS)
