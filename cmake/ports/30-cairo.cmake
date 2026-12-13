# Libraries for the cairo appserver and libos (next-steps item 8).
#
# Shared libraries in /usr/<package>/<version>, linked from /usr/index/{lib,
# include,lib/pkgconfig,bin}, with pkg-config files and freetype-config /
# xml2-config, so `-lcairo -lfontconfig $(freetype-config --libs)` resolve on
# Syllable.  cairo 1.18 and Pango 1.58 with what they need: FreeType 2.14,
# Expat, fontconfig 2.18, pixman 0.46, HarfBuzz, FriBidi, and GLib 2.90 with
# PCRE2 and libffi (GLib's GObject type system takes pthread rwlocks, which
# system/libs/libpthread has had since December 2026).  Step B of
# docs/cairo-branch-upgrade-audit-2026-11-15.md.
# Order: libpng, FreeType, Expat, fontconfig, pixman, gettext, PCRE2, libffi,
# GLib, FriBidi, HarfBuzz, cairo, Pango; libxml2 2.7.8 on its own.
#
# The ones later ports compile against are SYSROOT: their headers, libraries
# and (fixed) .pc files go into the staging sysroot.  libxml2 2.7.8 isn't:
# Webster compiles against the staging sysroot's static libxml2 2.6.29.

# All built with GCC 9.5.0 (COMPILER), its libgcc linked in: their users
# share only the C ABI.  -fgnu89-inline: these releases' "extern inline"
# (GLib's G_INLINE_FUNC, gnulib) means GNU89's, not C99's (GCC 5's default).
set(_cairo_cflags "CFLAGS=-O2 -fgnu89-inline")

set(_lib_links @lib:/usr/index/lib @lib/pkgconfig:/usr/index/lib/pkgconfig @include:/usr/index/include)

# The appserver and libos load these: init starts the appserver with the
# kernel's DLL_PATH (/system/libraries and /system/index/framework/libraries),
# which has no /usr/index/lib, so each library they load, and what those
# load, is linked from /system/libraries too, as FreeType's is.
# _syslibs(VAR soname...): VAR = lib/SONAME:/system/libraries/SONAME ...
function(_syslibs var)
  set(_l)
  foreach(_so ${ARGN})
    list(APPEND _l lib/${_so}:/system/libraries/${_so})
  endforeach()
  set(${var} ${_l} PARENT_SCOPE)
endfunction()

# Meson's threads dependency is -pthread, which the Syllable GCC takes without
# linking libpthread: the Meson ports that call pthreads link it by name (the
# cross file's link arguments, SyllablePorts.cmake, plus -lpthread)
set(_meson_pthread "-Dc_link_args=-static-libgcc -L${SYLLABLE_STAGING}/lib -lpthread"
                   "-Dcpp_link_args=-static-libgcc -L${SYLLABLE_STAGING}/lib -lpthread")

# Syllable's own libpthread (system/libs/libpthread; pthread.h is in the
# toolchain's sysroot), staged where the ports link: cairo 1.18 needs pthread
# mutexes, and fontconfig and pixman find threads the same way every build
# (they depend on this too)
add_custom_command(OUTPUT ${SYLLABLE_STAGING}/lib/libpthread.so
  COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:libpthread> ${SYLLABLE_STAGING}/lib/libpthread.so.2
  COMMAND ${CMAKE_COMMAND} -E create_symlink libpthread.so.2 ${SYLLABLE_STAGING}/lib/libpthread.so
  DEPENDS libpthread
  COMMENT "Staging libpthread for the ports")
add_custom_target(libpthread_staged DEPENDS ${SYLLABLE_STAGING}/lib/libpthread.so)


# FreeType, shared: the only FreeType (the appserver, its drivers, xpdf,
# fontconfig, cairo, Pango: syllable::freetype in Ports.cmake).  One copy in
# a process: Syllable's loader has no symbol versioning, so two would mix.
# freetype-config: fontconfig's configure and the Makefiles use it (not
# installed by default since 2.9).  No HarfBuzz, Brotli or bzip2; PNG (colour
# bitmap glyphs) left out too.
syllable_port(freetype
  PORT freetype-2.14.3
  URL https://download-mirror.savannah.gnu.org/releases/freetype/freetype-2.14.3.tar.xz
      https://download.savannah.gnu.org/releases/freetype/freetype-2.14.3.tar.xz
  SHA256 36bc4f1cc413335368ee656c42afca65c5a3987e8768cc28cf11ba775e785a5f
  PREFIX /usr/freetype/2.14.3
  COMPILER 9.5.0
  CONFIGURE ${_cairo_cflags} --enable-freetype-config --with-zlib=yes --with-bzip2=no
            --with-png=no --with-harfbuzz=no --with-brotli=no
  SHARED SYSROOT DEPENDS zlib
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libfreetype.so
  # /system/libraries too: the appserver, which init starts, needs it
  LINKS lib/libfreetype.so.6:/system/libraries/libfreetype.so.6
        @bin:/usr/index/bin ${_lib_links})

# Expat 2.11 (fontconfig's XML parser; the same soname, libexpat.so.1, as the
# release's 2.0.0).  It installs expat.pc, which fontconfig's Meson build
# finds it by.
_syslibs(_sys_expat libexpat.so.1)
syllable_port(expat
  PORT expat-2.11.0
  URL https://github.com/libexpat/libexpat/releases/download/R_2_11_0/expat-2.11.0.tar.xz
  SHA256 61e7614b602201c28a189dafee78f5bceaee192bbde46a930752ff09cf5542fa
  PREFIX /usr/expat/2.11.0
  COMPILER 9.5.0
  # Its entropy is /dev/urandom (a cross build can't look for it), opened
  # without O_CLOEXEC, which glibc 2.7 hasn't.  XML_ENABLE_VISIBILITY: its
  # configure marks the API for export only when it builds shared, which
  # libtool doesn't on Syllable until scripts/libtool-syllable.sh has run;
  # without it every symbol is hidden.
  CONFIGURE "CFLAGS=-O2 -DXML_DEV_URANDOM -DO_CLOEXEC=0 -DXML_ENABLE_VISIBILITY=1"
            --without-docbook --without-examples --without-tests
  SHARED SYSROOT
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libexpat.so
  LINKS @bin:/usr/index/bin ${_lib_links} ${_sys_expat})

# fontconfig 2.18 (Meson; Pango 1.58 needs 2.17 or later).  gperf is the
# build image's.  No cache is made at install (cache-build: that runs the
# Syllable fc-cache); fc-cache makes it on Syllable, at boot (the fontcache
# service, system/other/fonts).  Its own fonts.conf and conf.d are in
# SYLLABLE_FONTCONFIG_PREFIX/etc/fonts; Pyro's settings (system/other/fonts/
# pyro.conf) are linked into that conf.d.
set(SYLLABLE_FONTCONFIG_PREFIX /usr/fontconfig/2.18.4)
_syslibs(_sys_fontconfig libfontconfig.so.1)
syllable_port(fontconfig
  PORT fontconfig-2.18.4
  URL https://gitlab.freedesktop.org/api/v4/projects/890/packages/generic/fontconfig/2.18.4/fontconfig-2.18.4.tar.xz
  SHA256 95013637eff5f81d4871dd16cd098c273264c16d0f9f0b27cc43b81b2794bee3
  PREFIX ${SYLLABLE_FONTCONFIG_PREFIX}
  COMPILER 9.5.0
  STYLE meson
  CONFIGURE -Ddoc=disabled -Dnls=disabled -Dtests=disabled -Dtools=enabled
            -Dcache-build=disabled -Diconv=disabled -Dxml-backend=expat
            -Ddefault-fonts-dirs=/system/fonts -Dadditional-fonts-dirs=
            -Dcache-dir=/var/cache/fontconfig ${_meson_pthread}
  SHARED SYSROOT DEPENDS freetype expat libpthread_staged
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libfontconfig.so
  LINKS @bin:/usr/index/bin ${_lib_links} ${_sys_fontconfig})

# pixman: cairo's pixel engine (cairo 1.4 bundled it; 1.18 needs 0.40 or
# later).  Its MMX/SSE2/SSSE3 paths are picked at run time (cpuid).  Its
# thread-local cache is GCC's emulated TLS (the Syllable GCC has no native
# TLS).
_syslibs(_sys_pixman libpixman-1.so.0)
syllable_port(pixman
  PORT pixman-0.46.4
  URL https://www.cairographics.org/releases/pixman-0.46.4.tar.xz
  SHA256 a098c33924754ad43f981b740f6d576c70f9ed1006e12221b1845431ebce1239
  PREFIX /usr/pixman/0.46.4
  COMPILER 9.5.0
  STYLE meson
  CONFIGURE -Dgtk=disabled -Dlibpng=disabled -Dopenmp=disabled -Dtests=disabled
            -Ddemos=disabled
  SHARED SYSROOT DEPENDS libpthread_staged
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libpixman-1.so
  LINKS ${_lib_links} ${_sys_pixman})

# glibc has gettext (libintl) built in, so this is gettext-runtime's programs
# (gettext, ngettext, envsubst); the translation tools aren't needed on Syllable
syllable_port(gettext
  PORT gettext-0.17
  URL ${_gnu}/gettext/gettext-0.17.tar.gz ${_gnu2}/gettext/gettext-0.17.tar.gz
  SHA256 209638bb8e162f22c281145a34e220c66f1f6e9ff5e4c50c6f2ef2ded59537ba
  PREFIX /usr/gettext/0.17
  COMPILER 9.5.0
  CONFIGURE ${_cairo_cflags} --disable-java --disable-csharp --disable-openmp --without-emacs
            --disable-libasprintf --without-git --without-cvs
  # Only gettext-runtime is built and installed (-C: a SUBDIRS= override
  # would reach every sub-make).  The port's patch: gnulib's wchar.h vs glibc 2.7.
  MAKE_ARGS -C gettext-runtime
  SHARED
  LINKS @bin:/usr/index/bin)

# PCRE2 (GLib's GRegex).  8-bit only, no JIT.
_syslibs(_sys_pcre2 libpcre2-8.so.0)
syllable_port(pcre2
  PORT pcre2-10.49
  URL https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.49/pcre2-10.49.tar.bz2
  SHA256 53c156e1ba416a20da8e65395daa132da0d80e76910424caca3fcdae7831d384
  PREFIX /usr/pcre2/10.49
  COMPILER 9.5.0
  CONFIGURE "CFLAGS=-O2" --enable-pcre2-8 --disable-pcre2-16 --disable-pcre2-32 --disable-jit
  SHARED SYSROOT
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libpcre2-8.so
  LINKS @bin:/usr/index/bin ${_lib_links} ${_sys_pcre2})

# libffi (GObject's closures, GLib 2.29 and later).  i386 System V.
_syslibs(_sys_libffi libffi.so.8)
syllable_port(libffi
  PORT libffi-3.8.3
  URL https://github.com/libffi/libffi/releases/download/v3.8.3/libffi-3.8.3.tar.gz
  SHA256 ec4eced49619165c5a18a66b00a0a501250e74eb1b0e7b6547c8beabf95a98e2
  PREFIX /usr/libffi/3.8.3
  COMPILER 9.5.0
  CONFIGURE "CFLAGS=-O2" --disable-docs --disable-multi-os-directory --disable-exec-static-tramp
  SHARED SYSROOT
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libffi.so
  LINKS ${_lib_links} ${_sys_libffi})

# GLib 2.90 (Meson) with threads (Syllable's libpthread, rwlocks included),
# glibc's iconv and gettext, PCRE2 and libffi above, and its own gvdb
# (--wrap-mode=nodownload: the subproject the tarball ships, nothing
# downloaded).  The checks that would run a Syllable program are answered in
# the Meson cross file (SyllablePorts.cmake).  No file monitor backend of
# Syllable's own yet (GIO polls).  glib-syllable.h, forced into every source:
# what the toolchain's headers lack (O_CLOEXEC, GCond's timed wait).
_syslibs(_sys_glib libglib-2.0.so.0 libgobject-2.0.so.0 libgio-2.0.so.0 libgmodule-2.0.so.0)
syllable_port(glib
  PORT glib-2.90.2
  URL https://download.gnome.org/sources/glib/2.90/glib-2.90.2.tar.xz
  SHA256 edf473b4f5ee70a31d2410622ee605dc4a2c8c46dbc0ec53c9abbaf3960232fd
  PREFIX /usr/glib/2.90.2
  COMPILER 9.5.0
  STYLE meson
  CONFIGURE --wrap-mode=nodownload
            -Dselinux=disabled -Dxattr=false -Dlibmount=disabled -Dman-pages=disabled
            -Ddocumentation=false -Dtests=false -Dinstalled_tests=false -Dnls=disabled
            -Dsysprof=disabled -Dlibelf=disabled -Dintrospection=disabled -Ddtrace=disabled
            -Dsystemtap=disabled -Doss_fuzz=disabled -Dglib_debug=disabled ${_meson_pthread}
            "-Dc_args=-I${SYLLABLE_STAGING}/include -include ${CMAKE_CURRENT_LIST_DIR}/glib-syllable.h"
  SHARED SYSROOT DEPENDS pcre2 libffi zlib libpthread_staged
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libgobject-2.0.so ${SYLLABLE_STAGING}/lib/libglib-2.0.so
             ${SYLLABLE_STAGING}/lib/libgio-2.0.so
  LINKS @bin:/usr/index/bin ${_lib_links} ${_sys_glib})
# glib-mkenums and glib-genmarshal (Python scripts) into the staging
# sysroot's bin, where glib-2.0.pc says they are: Pango's Meson build runs them
ExternalProject_Add_Step(glib stage_tools
  COMMAND ${CMAKE_COMMAND} -E copy
          ${CMAKE_BINARY_DIR}/ports/glib/dest/usr/glib/2.90.2/bin/glib-mkenums
          ${CMAKE_BINARY_DIR}/ports/glib/dest/usr/glib/2.90.2/bin/glib-genmarshal
          ${SYLLABLE_STAGING}/bin/
  DEPENDEES build
  COMMENT "Staging GLib's code generators")

# FriBidi (Pango's bidirectional text)
_syslibs(_sys_fribidi libfribidi.so.0)
syllable_port(fribidi
  PORT fribidi-1.0.18
  URL https://github.com/fribidi/fribidi/releases/download/v1.0.18/fribidi-1.0.18.tar.xz
  SHA256 1de5e8073d035388b71d0b2d452b1da1f8caeea8a7702997b401fe1b6250727f
  PREFIX /usr/fribidi/1.0.18
  COMPILER 9.5.0
  STYLE meson
  CONFIGURE -Ddocs=false -Dtests=false -Dbin=false
  SHARED SYSROOT
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libfribidi.so
  LINKS ${_lib_links} ${_sys_fribidi})

# HarfBuzz (Pango's shaping), on FreeType; no GLib, cairo or ICU parts, no
# tools.  C++11 without exceptions or RTTI, linked as C (with_libstdcxx off,
# its default), so it needs no libstdc++ at run time.
_syslibs(_sys_harfbuzz libharfbuzz.so.0)
syllable_port(harfbuzz
  PORT harfbuzz-15.2.0
  URL https://github.com/harfbuzz/harfbuzz/releases/download/15.2.0/harfbuzz-15.2.0.tar.xz
  SHA256 e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb
  PREFIX /usr/harfbuzz/15.2.0
  COMPILER 9.5.0
  STYLE meson
  CONFIGURE -Dfreetype=enabled -Dglib=disabled -Dgobject=disabled -Dcairo=disabled
            -Dchafa=disabled -Dicu=disabled -Dpng=disabled -Dzlib=disabled
            -Dtests=disabled -Dintrospection=disabled -Ddocs=disabled -Dutilities=disabled
            -Draster=disabled -Dvector=disabled -Dgpu=disabled -Dsubset=disabled
            -Dbenchmark=disabled ${_meson_pthread}
  SHARED SYSROOT DEPENDS freetype libpthread_staged
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libharfbuzz.so
  LINKS ${_lib_links} ${_sys_harfbuzz})

# cairo 1.18 (Meson): the image surface with FreeType/fontconfig fonts, PNG
# (the one libpng, Ports.cmake), and PostScript, PDF and SVG output.  No X.
# No GLib (cairo-gobject), no tests.  The port's patch
# (Builder/packages/cairo-1.18.4): its private struct stat is renamed, as
# Syllable's <stdio.h> brings in <sys/stat.h>.
_syslibs(_sys_cairo libcairo.so.2)
syllable_port(cairo
  PORT cairo-1.18.4
  URL https://www.cairographics.org/releases/cairo-1.18.4.tar.xz
  SHA256 445ed8208a6e4823de1226a74ca319d3600e83f6369f99b14265006599c32ccb
  PREFIX /usr/cairo/1.18.4
  COMPILER 9.5.0
  STYLE meson
  CONFIGURE -Dxlib=disabled -Dxcb=disabled -Dquartz=disabled -Ddwrite=disabled -Dtee=disabled
            -Dfreetype=enabled -Dfontconfig=enabled -Dzlib=enabled -Dpng=enabled
            -Dglib=disabled -Dspectre=disabled -Dlzo=disabled -Dsymbol-lookup=disabled
            -Dtests=disabled -Dgtk_doc=false
  SHARED SYSROOT DEPENDS pixman fontconfig zlib libpng libpthread_staged
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libcairo.so
  LINKS ${_lib_links} ${_sys_cairo})
# cairo 1.4's files in a staging sysroot built before cairo 1.18 (its
# cairo-png.pc, cairo-svg.pc... would tell Pango there is PNG support), gone
# before 1.18 installs its own
ExternalProject_Add_Step(cairo remove_old
  COMMAND sh -c "rm -f $0/lib/pkgconfig/cairo*.pc $0/lib/libcairo.so* $0/lib/libcairo.la" ${SYLLABLE_STAGING}
  DEPENDEES patch DEPENDERS build
  COMMENT "Removing an older cairo from the staging sysroot")

# Pango 1.58 (Meson): pangocairo, pangoft2 and pangofc; shaping by
# HarfBuzz (no modules since 1.44).  No libthai, Xft or introspection.
_syslibs(_sys_pango libpango-1.0.so.0 libpangoft2-1.0.so.0 libpangocairo-1.0.so.0)
syllable_port(pango
  PORT pango-1.58.2
  URL https://download.gnome.org/sources/pango/1.58/pango-1.58.2.tar.xz
  SHA256 342385b6ca3b7c73455d7c80a13b7dbe4489e00bc3bd4c5bd6ed4dce421e374a
  PREFIX /usr/pango/1.58.2
  COMPILER 9.5.0
  STYLE meson
  CONFIGURE -Dintrospection=disabled -Ddocumentation=false -Dman-pages=false
            -Dbuild-testsuite=false -Dbuild-examples=false -Dsysprof=disabled
            -Dlibthai=disabled -Dxft=disabled -Dfontconfig=enabled -Dfreetype=enabled
            -Dcairo=enabled ${_meson_pthread}
  SHARED SYSROOT DEPENDS glib fribidi harfbuzz cairo libpthread_staged
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/libpango-1.0.so ${SYLLABLE_STAGING}/lib/libpangocairo-1.0.so
  LINKS @bin:/usr/index/bin ${_lib_links} ${_sys_pango})

# The release's system libxml2, shared (Webster keeps its static 2.6.29).
# In /system/libraries for librsvg (below).
_syslibs(_sys_libxml2 libxml2.so.2)
syllable_port(libxml2_shared
  PORT LibraryXML2-2.7.8
  URL http://xmlsoft.org/sources/libxml2-2.7.8.tar.gz
  SHA256 cda23bc9ebd26474ca8f3d67e7d1c4a1f1e7106364b690d822e009fdc3c417ec
  PREFIX /usr/libxml2/2.7.8
  COMPILER 9.5.0
  CONFIGURE ${_cairo_cflags} --without-python --without-threads --with-zlib=${SYLLABLE_STAGING}
  SHARED DEPENDS zlib
  LINKS @bin:/usr/index/bin ${_lib_links} ${_sys_libxml2})

# SVG rendering, for the SVG translator (system/sys/translators/svg), from
# GNOME's release tarball.  librsvg 2.22's configure requires GTK+'s
# gdk-pixbuf, which Syllable hasn't, so the port (Builder/packages/
# librsvg-2.22.3) builds just the library with its own Makefile and
# config.h, a small GdkPixbuf stand-in, and a patch that includes it (and
# <cairo/cairo.h>) and skips embedded raster images.  libxml2 is the shared
# 2.7.8 above (the staging sysroot's is Webster's static 2.6.29).  The
# appserver's Pyro window decorator loads it (its button glyphs), so it is in
# /system/libraries too.
_syslibs(_sys_librsvg librsvg-2.so.2)
set(_xml2 ${CMAKE_BINARY_DIR}/ports/libxml2_shared/dest/usr/libxml2/2.7.8)
syllable_port(librsvg
  PORT librsvg-2.22.3
  URL https://download.gnome.org/sources/librsvg/2.22/librsvg-2.22.3.tar.gz
      http://old-releases.ubuntu.com/ubuntu/pool/main/libr/librsvg/librsvg_2.22.3.orig.tar.gz
  SHA256 5a354363470fcabc61deb688a6c6f4d864ff75bd06d70ef9373e17ef956791a8
  PREFIX /usr/librsvg/2.22.3
  COMPILER 9.5.0
  STYLE plain
  # -include glib.h: its sources include single GLib headers (<glib/gtypes.h>),
  # which GLib after 2.30 refuses unless <glib.h> came first
  MAKE_ARGS "CFLAGS=-O2 -include glib.h" PCPREFIX=/usr/librsvg/2.22.3
            XML_CFLAGS=-I${_xml2}/include/libxml2 "XML_LIBS=-L${_xml2}/lib -lxml2"
  SHARED SYSROOT DEPENDS pango libxml2_shared
  BYPRODUCTS ${SYLLABLE_STAGING}/lib/librsvg-2.so
  LINKS ${_lib_links} ${_sys_librsvg})

# To link against (the SVG translator): librsvg and what its headers use.
# Each library here is a BYPRODUCTS of its port above, so that Ninja knows
# which port makes it in a clean build tree.
add_library(syllable_librsvg INTERFACE)
target_include_directories(syllable_librsvg SYSTEM INTERFACE
  ${SYLLABLE_STAGING}/include/librsvg-2 ${SYLLABLE_STAGING}/include/glib-2.0
  ${SYLLABLE_STAGING}/lib/glib-2.0/include ${SYLLABLE_STAGING}/include/cairo
  ${SYLLABLE_STAGING}/include)              # rsvg-cairo.h: <cairo/cairo.h>
target_link_libraries(syllable_librsvg INTERFACE
  ${SYLLABLE_STAGING}/lib/librsvg-2.so ${SYLLABLE_STAGING}/lib/libcairo.so
  ${SYLLABLE_STAGING}/lib/libgobject-2.0.so ${SYLLABLE_STAGING}/lib/libglib-2.0.so)
add_dependencies(syllable_librsvg librsvg)
add_library(syllable::librsvg ALIAS syllable_librsvg)

# To link against cairo and Pango (libos, and the appserver on libos): the
# headers' directories, and the libraries by -l from the staging sysroot (the
# ports' pkg-config --libs, flattened).  Ordered after the pango port, which
# comes after all the others here.
add_library(syllable_cairo INTERFACE)
target_include_directories(syllable_cairo SYSTEM INTERFACE
  ${SYLLABLE_STAGING}/include/cairo ${SYLLABLE_STAGING}/include/pango-1.0
  ${SYLLABLE_STAGING}/include/harfbuzz           # Pango's headers include <hb.h>
  ${SYLLABLE_STAGING}/include/glib-2.0 ${SYLLABLE_STAGING}/lib/glib-2.0/include
  ${SYLLABLE_STAGING}/include/freetype2 ${SYLLABLE_STAGING}/include)
target_link_directories(syllable_cairo INTERFACE ${SYLLABLE_STAGING}/lib)
target_link_libraries(syllable_cairo INTERFACE
  -lpangocairo-1.0 -lpangoft2-1.0 -lpango-1.0 -lharfbuzz -lcairo -lfontconfig -lfreetype
  -lgobject-2.0 -lglib-2.0)
add_dependencies(syllable_cairo pango)
add_library(syllable::cairo ALIAS syllable_cairo)
