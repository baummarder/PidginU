EXTRA_DIST = Makefile.mingw README.md

AM_CPPFLAGS = -I$(top_srcdir)/libpurple -I$(top_builddir)/libpurple $(GLIB_CFLAGS) $(DEBUG_CFLAGS)
AM_CFLAGS = $(st)

if STATIC_SIGNAL
st = -DPURPLE_STATIC_PRPL
noinst_LTLIBRARIES = libsignal.la
else
st =
pkg_LTLIBRARIES = libsignal.la
endif

libsignal_la_SOURCES = protocol.c
libsignal_la_LDFLAGS = -module -avoid-version
libsignal_la_LIBADD = $(GLIB_LIBS)
