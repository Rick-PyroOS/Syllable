# Third-party software: Builder ports (Builder/packages/<PORT>) cross-built
# with their own configure scripts, and glibc from the toolchain's sysroot.
#
#   syllable_port(NAME PORT dir URL url... SHA256 hash PREFIX /system/resources/...
#                 [CONFIGURE args...] [CACHE file] [MAKE_ARGS args...]
#                 [LINKS target:link ...] [STYLE zlib] [DEST sysroot] [SYSROOT] [SHARED]
#                 [COMPILER 4.1.2|9.5.0]
#                 [DEPENDS ports...] [BYPRODUCTS files...]
#                 [BUILD_TARGETS targets...] [INSTALL_TARGETS targets...])
#       Downloads and checks the source, applies the port, configures for
#       i586-pc-syllable with PREFIX, builds, installs into the build tree and
#       strips it; `cmake --install` copies it into the boot volume.
#       URL can list mirrors: each is tried in turn until one downloads.
#       CACHE is a CONFIG_SITE file answering the configure checks that cannot
#       run when cross compiling.  LINKS: TARGET (relative to PREFIX) to LINK
#       (absolute); @DIR:/LINKDIR links every file in PREFIX/DIR.
#       STYLE zlib: zlib's own configure (no --host, builds in its source).
#       STYLE plain: no configure, just its Makefile, in its source (bzip2,
#       Info-ZIP); MAKE_ARGS name the compiler, and the install gets
#       prefix= and PREFIX= pointing into the build tree.
#       STYLE openssl: OpenSSL's Configure (linux-elf, static, no assembler),
#       in its source.
#       STYLE icu: ICU (source/configure), cross-built with a host ICU built
#       first in the same tree (ICU needs its own tools at build time).
#       STYLE meson: a Meson project (cairo 1.18...), cross-built with the
#       tree's own Meson (meson_host) and a cross file for i586-pc-syllable
#       (${CMAKE_BINARY_DIR}/meson-cross.ini); CONFIGURE is Meson options
#       (-Dxlib=disabled...).  SHARED and DEST sysroot set default_library.
#       DEST sysroot: a static, build-time-only library (the release's "stage"
#       packages, e.g. FreeType): installed into the staging sysroot that later
#       components compile against (SYLLABLE_STAGING), not onto the boot volume.
#       SYSROOT: a system package whose headers and libraries later components
#       also need at build time (e.g. zlib).  Its pkg-config files are pointed
#       at the staging sysroot there, and its libtool archives left out.
#       SHARED: shared libraries (--enable-shared --disable-static), with the
#       package's libtool taught about Syllable after configure
#       (scripts/libtool-syllable.sh); it finds the other ports' pkg-config
#       files in the staging sysroot only (PKG_CONFIG_LIBDIR).
#       COMPILER: the GCC this port is built with, whichever builds the system
#       (SYLLABLE_COMPILER); 9.5.0 links its libgcc in (-static-libgcc), so
#       only the C ABI is shared with the rest.  sb configure
#       -DSYLLABLE_COMPILER_<name>=9.5.0 sets it for one port without editing.
#       BUILD_TARGETS / INSTALL_TARGETS: the make targets to build and to
#       install with (default: all, and install), for a tree of which only a
#       part is wanted (gdbserver from the gdb tree: all-gdbserver).

set(SYLLABLE_BUILDER_PORTS ${PROJECT_SOURCE_DIR}/system/apps/utils/Builder/packages)
set(SYLLABLE_STAGING ${CMAKE_BINARY_DIR}/sysroot/usr)
file(MAKE_DIRECTORY ${SYLLABLE_STAGING}/include ${SYLLABLE_STAGING}/lib ${SYLLABLE_STAGING}/bin)
get_filename_component(_cross_bin ${CMAKE_C_COMPILER} DIRECTORY)
# Parallel jobs inside each port's (and Webster's) make; ninja's -j doesn't
# reach them.  sb configure -DSYLLABLE_JOBS=2 on a shared machine.
cmake_host_system_information(RESULT _cores QUERY NUMBER_OF_LOGICAL_CORES)
set(SYLLABLE_JOBS ${_cores} CACHE STRING "Parallel jobs for the ports' and Webster's make")
option(SYLLABLE_PORTS_KEEP "Keep each port's source and build trees after it is installed" OFF)

# syllable_port_register(TARGET...): mark targets as ports, so the `ports`
# target (CMakeLists.txt, at the end) builds them, and `sb` builds `ports`
# before the rest of the OS.  syllable_port() registers its own target; call
# this after every other third-party ExternalProject_Add or unpack target.
function(syllable_port_register)
  set_property(GLOBAL APPEND PROPERTY SYLLABLE_PORT_TARGETS ${ARGN})
endfunction()

# pkg-config for the build host, which the SHARED ports' configure scripts use
# (the build image has none): it reads only the staging sysroot's .pc files.
set(SYLLABLE_HOST_PKG_CONFIG ${CMAKE_BINARY_DIR}/host-pkgconfig/bin/pkg-config)
ExternalProject_Add(pkgconfig_host
  PREFIX ${CMAKE_BINARY_DIR}/ports/pkgconfig_host
  URL https://pkgconfig.freedesktop.org/releases/pkg-config-0.29.2.tar.gz
  URL_HASH SHA256=6fc69c01688c9458a57eb9a1664c9aba372ccda420a02bf4429fe610e7e7d591
  DOWNLOAD_DIR ${CMAKE_BINARY_DIR}/downloads
  DOWNLOAD_EXTRACT_TIMESTAMP ON
  INSTALL_DIR ${CMAKE_BINARY_DIR}/host-pkgconfig
  CONFIGURE_COMMAND env -u TARGET CC=/usr/bin/gcc "CFLAGS=-O2 -w" <SOURCE_DIR>/configure
                    --prefix=<INSTALL_DIR> --with-internal-glib --disable-host-tool
  BUILD_COMMAND env -u TARGET make -j${SYLLABLE_JOBS}
  INSTALL_COMMAND env -u TARGET make install
  BUILD_BYPRODUCTS ${SYLLABLE_HOST_PKG_CONFIG}
  LOG_CONFIGURE ON LOG_BUILD ON LOG_INSTALL ON LOG_OUTPUT_ON_FAILURE ON)
syllable_port_register(pkgconfig_host)

# Meson for the build host, which the STYLE meson ports (cairo 1.18, GLib,
# Pango...) are built with: pure Python, run from its source (the build image
# has Python 3, no Meson).  Ninja is the build image's.  1.11: fontconfig 2.18
# needs it; 1.12 and later need Python 3.10, and the build image has 3.8.
set(SYLLABLE_MESON_VERSION 1.11.1)
set(SYLLABLE_MESON_SHA256 6788ae299979643f8d841bcaf64352558436cae45a0355148a3aeeccf7913866)
set(SYLLABLE_HOST_MESON ${CMAKE_BINARY_DIR}/host-meson/meson.py)
ExternalProject_Add(meson_host
  PREFIX ${CMAKE_BINARY_DIR}/ports/meson_host
  URL https://github.com/mesonbuild/meson/releases/download/${SYLLABLE_MESON_VERSION}/meson-${SYLLABLE_MESON_VERSION}.tar.gz
  URL_HASH SHA256=${SYLLABLE_MESON_SHA256}
  DOWNLOAD_DIR ${CMAKE_BINARY_DIR}/downloads
  DOWNLOAD_EXTRACT_TIMESTAMP ON
  SOURCE_DIR ${CMAKE_BINARY_DIR}/host-meson
  CONFIGURE_COMMAND "" BUILD_COMMAND "" INSTALL_COMMAND ""
  BUILD_BYPRODUCTS ${SYLLABLE_HOST_MESON})
syllable_port_register(meson_host)

# The cross file the STYLE meson ports use: GCC 9.5.0 (Meson projects want
# C99/C11; 4.1.2 is too old for them), the staging sysroot's headers,
# libraries and pkg-config files
set(SYLLABLE_MESON_CROSS ${CMAKE_BINARY_DIR}/meson-cross.ini)
file(WRITE ${SYLLABLE_MESON_CROSS} "# Written by cmake/SyllablePorts.cmake
[binaries]
c = '${SYLLABLE_TOOLCHAIN_ROOT}/bin/i586-pc-syllable-gcc'
cpp = '${SYLLABLE_TOOLCHAIN_ROOT}/bin/i586-pc-syllable-g++'
ar = '${SYLLABLE_TOOLCHAIN_ROOT}/bin/i586-pc-syllable-ar'
strip = '${SYLLABLE_TOOLCHAIN_ROOT}/bin/i586-pc-syllable-strip'
pkg-config = '${SYLLABLE_HOST_PKG_CONFIG}'

[properties]
pkg_config_libdir = '${SYLLABLE_STAGING}/lib/pkgconfig'
# GLib's checks that run a program, answered for glibc 2.7 on i586 (GLib's
# cross-compiling notes)
have_c99_vsnprintf = true
have_c99_snprintf = true
have_unix98_printf = true
va_val_copy = true
growing_stack = false
have_strlcpy = false
have_proc_self_cmdline = false

[built-in options]
c_args = ['-I${SYLLABLE_STAGING}/include']
cpp_args = ['-I${SYLLABLE_STAGING}/include']
c_link_args = ['-static-libgcc', '-L${SYLLABLE_STAGING}/lib']
cpp_link_args = ['-static-libgcc', '-L${SYLLABLE_STAGING}/lib']

[host_machine]
system = 'syllable'
cpu_family = 'x86'
cpu = 'i586'
endian = 'little'
")

function(_syllable_links prefix)
  foreach(spec ${ARGN})
    string(REPLACE ":" ";" parts ${spec})
    list(GET parts 0 target)
    list(GET parts 1 link)
    if(target MATCHES "^@(.*)")
      set(dir ${CMAKE_MATCH_1})
      # a shell loop: CMake lists break on file names like coreutils' "["
      install(CODE "
        set(root \$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX})
        file(MAKE_DIRECTORY \${root}${link})
        execute_process(COMMAND sh -c \"for f in \\\"\$1\\\"/*; do [ \\\${f##*/} = pkgconfig ] || ln -sfn ${prefix}/${dir}/\\\${f##*/} \\\"\$2\\\"/; done\"
                        sh \${root}${prefix}/${dir} \${root}${link} COMMAND_ERROR_IS_FATAL ANY)")
    else()
      get_filename_component(linkdir ${link} DIRECTORY)
      install(CODE "
        set(root \$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX})
        file(MAKE_DIRECTORY \${root}${linkdir})
        file(CREATE_LINK ${prefix}/${target} \${root}${link} SYMBOLIC)")
    endif()
  endforeach()
endfunction()

function(syllable_port name)
  cmake_parse_arguments(A "SYSROOT;SHARED" "PORT;SHA256;PREFIX;CACHE;STYLE;DEST;COMPILER"
                        "URL;CONFIGURE;MAKE_ARGS;LINKS;DEPENDS;BYPRODUCTS;BUILD_TARGETS;INSTALL_TARGETS" ${ARGN})
  if(NOT A_INSTALL_TARGETS)
    set(A_INSTALL_TARGETS install)
  endif()
  set(dest ${CMAKE_BINARY_DIR}/ports/${name}/dest)
  set(cache /dev/null)
  if(A_CACHE)
    set(cache ${A_CACHE})
  endif()
  if(A_DEST STREQUAL "sysroot")
    set(A_PREFIX ${SYLLABLE_STAGING})
    set(destdir "")
    if(A_STYLE STREQUAL "meson")
      list(APPEND A_CONFIGURE -Ddefault_library=static)
    elseif(NOT A_STYLE STREQUAL "openssl")   # autoconf's options; OpenSSL's Configure has its own
      list(APPEND A_CONFIGURE --disable-shared --enable-static)
    endif()
  else()
    set(destdir ${dest})
  endif()
  # --unset=TARGET: the build image exports TARGET=i586-pc-syllable, which
  # Makefiles that use their own TARGET variable (ICU) pick up
  if(DEFINED SYLLABLE_COMPILER_${name})
    set(A_COMPILER ${SYLLABLE_COMPILER_${name}})
  endif()
  set(bin ${_cross_bin})
  set(ldflags -L${SYLLABLE_STAGING}/lib)
  if(A_COMPILER STREQUAL "4.1.2")
    set(bin ${SYLLABLE_TOOLCHAIN_ROOT}/gcc-4.1.2/bin)
  elseif(A_COMPILER STREQUAL "9.5.0")
    set(bin ${SYLLABLE_TOOLCHAIN_ROOT}/bin)
    set(ldflags "-static-libgcc -L${SYLLABLE_STAGING}/lib")
  elseif(A_COMPILER)
    message(FATAL_ERROR "syllable_port(${name}): COMPILER must be 4.1.2 or 9.5.0, not ${A_COMPILER}")
  endif()
  set(env ${CMAKE_COMMAND} -E env --unset=TARGET PATH=${bin}:${SYLLABLE_STAGING}/bin:$ENV{PATH}
      CC=i586-pc-syllable-gcc CXX=i586-pc-syllable-g++ AR=i586-pc-syllable-ar
      RANLIB=i586-pc-syllable-ranlib STRIP=i586-pc-syllable-strip CONFIG_SITE=${cache}
      CPPFLAGS=-I${SYLLABLE_STAGING}/include "LDFLAGS=${ldflags}")
  if(A_SHARED)
    # (only here: a changed command rebuilds every port)
    list(APPEND env PKG_CONFIG=${SYLLABLE_HOST_PKG_CONFIG}
         PKG_CONFIG_LIBDIR=${SYLLABLE_STAGING}/lib/pkgconfig PKG_CONFIG_PATH=)
    if(A_STYLE STREQUAL "meson")
      list(APPEND A_CONFIGURE -Ddefault_library=shared)
    else()
      list(APPEND A_CONFIGURE --enable-shared --disable-static)
    endif()
    list(APPEND A_DEPENDS pkgconfig_host)
  endif()
  if(A_STYLE STREQUAL "zlib")
    set(configure ${env} CFLAGS=-O2 <SOURCE_DIR>/configure --prefix=${A_PREFIX} ${A_CONFIGURE})
    set(install ${env} make install prefix=${destdir}${A_PREFIX})
    set(in_source BUILD_IN_SOURCE ON)
  elseif(A_STYLE STREQUAL "plain")
    set(configure ${CMAKE_COMMAND} -E true)
    set(install ${env} make ${A_INSTALL_TARGETS} ${A_MAKE_ARGS}
        prefix=${destdir}${A_PREFIX} PREFIX=${destdir}${A_PREFIX})
    set(in_source BUILD_IN_SOURCE ON)
  elseif(A_STYLE STREQUAL "openssl")
    # Configure takes the compiler from CC; no-asm: its x86 assembler is ELF/Linux
    set(configure ${env} perl <SOURCE_DIR>/Configure linux-elf no-shared no-asm no-threads
                  --prefix=${A_PREFIX} --openssldir=${A_PREFIX}/ssl ${A_CONFIGURE})
    set(install ${env} make install_sw INSTALL_PREFIX=${destdir})
    set(in_source BUILD_IN_SOURCE ON)
    # -j1: OpenSSL 0.9.8's Makefiles are not parallel-safe.  EX_LIBS empty: its
    # programs would link -ldl, which is not in the sysroot; only the static
    # libraries are used, and their users link -ldl themselves.
    set(A_MAKE_ARGS -j1 EX_LIBS= build_libs ${A_MAKE_ARGS})
    set(install ${CMAKE_COMMAND} -E make_directory ${destdir}${A_PREFIX}/lib ${destdir}${A_PREFIX}/include/openssl
        COMMAND ${CMAKE_COMMAND} -E copy libssl.a libcrypto.a ${destdir}${A_PREFIX}/lib
        COMMAND sh -c "cp -L include/openssl/*.h $0/include/openssl/" ${destdir}${A_PREFIX})
  elseif(A_STYLE STREQUAL "icu")
    # ICU 3.6 cannot fully cross-build: its data step runs the target's own
    # tools.  So a host ICU is built first (tools and data), only the libraries
    # (common, stubdata) are cross-built, and the host's data archive becomes
    # libsicudata.a through genccode (an assembler file of the data).
    set(host <BINARY_DIR>/host)
    set(hostenv env -u TARGET LD_LIBRARY_PATH=${host}/lib)
    set(configure
      ${CMAKE_COMMAND} -E make_directory ${host}
      COMMAND ${CMAKE_COMMAND} -E chdir ${host} env -u TARGET CC=/usr/bin/gcc CXX=/usr/bin/g++
              CFLAGS=-O1 "CXXFLAGS=-O1 -std=gnu++98 -Wno-narrowing" sh <SOURCE_DIR>/source/configure
              --disable-threads --disable-extras --disable-samples --disable-tests
      COMMAND ${CMAKE_COMMAND} -E chdir ${host} env -u TARGET make -j1    # its data Makefile races in parallel
      COMMAND ${env} sh <SOURCE_DIR>/source/configure --build=x86_64-pc-linux-gnu
              --host=i586-pc-syllable --prefix=${A_PREFIX} --with-cross-build=${host}
              ${A_CONFIGURE})
    set(A_BUILD_COMMAND
      ${CMAKE_COMMAND} -E make_directory <BINARY_DIR>/lib <BINARY_DIR>/bin   # the top-level make would
      # ICU's lib(member) archive rules run one ar per object, which race under
      # -j and corrupt libsicuuc.a; and its configure stores the host /usr/bin/ar
      # (AC_PATH_PROG ignores a relative AR), so AR is given on the make line.
      COMMAND ${env} make -j1 -C common AR=i586-pc-syllable-ar
      COMMAND ${env} make -C stubdata AR=i586-pc-syllable-ar
      COMMAND ${hostenv} ${host}/bin/genccode -a gcc -e icudt36 -d <BINARY_DIR>
              <SOURCE_DIR>/source/data/in/icudt36l.dat   # the full data, as shipped
      COMMAND ${env} i586-pc-syllable-gcc -c <BINARY_DIR>/icudt36l_dat.s -o <BINARY_DIR>/icudt36l_dat.o
      COMMAND ${env} i586-pc-syllable-ar rcs <BINARY_DIR>/lib/libsicudata.a <BINARY_DIR>/icudt36l_dat.o)
    set(install ${env} make -C common install DESTDIR=${destdir} AR=i586-pc-syllable-ar
        COMMAND ${CMAKE_COMMAND} -E copy <BINARY_DIR>/lib/libsicudata.a ${destdir}${A_PREFIX}/lib)
    set(in_source "")
  elseif(A_STYLE STREQUAL "meson")
    # Meson's own build directory (a fresh one each time: the step starts
    # again from the tarball), then ninja and meson install into dest
    set(meson ${env} python3 ${SYLLABLE_HOST_MESON})
    set(configure ${CMAKE_COMMAND} -E rm -rf <BINARY_DIR>/meson
        COMMAND ${meson} setup <BINARY_DIR>/meson <SOURCE_DIR> --cross-file ${SYLLABLE_MESON_CROSS}
                --prefix=${A_PREFIX} --libdir=lib --buildtype=release --wrap-mode=nofallback
                -Db_staticpic=true ${A_CONFIGURE})
    set(A_BUILD_COMMAND ${env} ninja -C <BINARY_DIR>/meson -j${SYLLABLE_JOBS})
    set(install ${env} DESTDIR=${destdir} python3 ${SYLLABLE_HOST_MESON} install -C <BINARY_DIR>/meson --no-rebuild)
    set(in_source "")
    list(APPEND A_DEPENDS meson_host pkgconfig_host)
  else()
    set(configure)
    if(A_SHARED)
      set(configure ${PROJECT_SOURCE_DIR}/cmake/scripts/libtool-syllable.sh <SOURCE_DIR> configure COMMAND)
    endif()
    list(APPEND configure ${env} <SOURCE_DIR>/configure --build=x86_64-pc-linux-gnu
                  --host=i586-pc-syllable --prefix=${A_PREFIX} --disable-nls ${A_CONFIGURE})
    if(A_SHARED)
      list(APPEND configure COMMAND ${PROJECT_SOURCE_DIR}/cmake/scripts/libtool-syllable.sh <BINARY_DIR>)
    else()
      list(APPEND configure COMMAND ${PROJECT_SOURCE_DIR}/cmake/scripts/libtool-syllable.sh <BINARY_DIR> static)
    endif()
    set(install ${env} make ${A_INSTALL_TARGETS} DESTDIR=${destdir} ${A_MAKE_ARGS})
    set(in_source "")
  endif()
  if(A_BUILD_COMMAND)
    set(build ${A_BUILD_COMMAND})
  else()
    set(build ${env} make -j${SYLLABLE_JOBS} ${A_MAKE_ARGS} ${A_BUILD_TARGETS})
  endif()
  # SYLLABLE_PORTS_KEEP=ON keeps each port's source and build trees (for
  # looking into a port); by default they're emptied once it's installed
  set(cleanup "")
  if(NOT SYLLABLE_PORTS_KEEP)
    set(cleanup COMMAND find <SOURCE_DIR> <BINARY_DIR> -mindepth 1 -delete)
  endif()
  set(after_install "")
  if(NOT A_DEST STREQUAL "sysroot")
    list(APPEND after_install
      COMMAND ${PROJECT_SOURCE_DIR}/cmake/scripts/strip-tree.sh ${CMAKE_STRIP} ${dest})
  endif()
  if(A_SYSROOT)
    # headers and libraries for later components to compile and link against
    list(APPEND after_install
      COMMAND ${CMAKE_COMMAND} -E copy_directory ${dest}${A_PREFIX}/include ${SYLLABLE_STAGING}/include
      COMMAND ${CMAKE_COMMAND} -E copy_directory ${dest}${A_PREFIX}/lib ${SYLLABLE_STAGING}/lib
      COMMAND ${PROJECT_SOURCE_DIR}/cmake/scripts/stage-fixup.sh ${SYLLABLE_STAGING} ${A_PREFIX})
  endif()
  ExternalProject_Add(${name}
    PREFIX ${CMAKE_BINARY_DIR}/ports/${name}
    URL ${A_URL} URL_HASH SHA256=${A_SHA256}
    DOWNLOAD_DIR ${CMAKE_BINARY_DIR}/downloads
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    DEPENDS ${A_DEPENDS}
    BUILD_BYPRODUCTS ${A_BYPRODUCTS}
    ${in_source}
    PATCH_COMMAND ${PROJECT_SOURCE_DIR}/cmake/scripts/apply-port.sh <SOURCE_DIR> ${SYLLABLE_BUILDER_PORTS}/${A_PORT}
    # Configure, build and install are one step, which ends by emptying the
    # source and build trees (only dest, the installed files, is kept).  When
    # any of the three commands changes, the step runs again from the
    # tarball (ensure-source.sh).
    CONFIGURE_COMMAND ""
    BUILD_COMMAND ${PROJECT_SOURCE_DIR}/cmake/scripts/ensure-source.sh <SOURCE_DIR>
                    ${CMAKE_BINARY_DIR}/ports/${name}/src/${name}-stamp/extract-${name}.cmake
                    ${SYLLABLE_BUILDER_PORTS}/${A_PORT}
          COMMAND ${configure}
          COMMAND ${build}
          COMMAND ${CMAKE_COMMAND} -E rm -rf ${dest}
          COMMAND ${install}
          ${after_install}
          ${cleanup}
    INSTALL_COMMAND ""
    LOG_BUILD ON LOG_OUTPUT_ON_FAILURE ON)
  # a changed port (its patch...) patches the source again (apply-port.sh)
  file(GLOB_RECURSE _port_files CONFIGURE_DEPENDS ${SYLLABLE_BUILDER_PORTS}/${A_PORT}/*)
  if(_port_files)
    ExternalProject_Add_StepDependencies(${name} patch ${_port_files})
  endif()
  if(NOT A_DEST STREQUAL "sysroot")
    install(DIRECTORY ${dest}/ DESTINATION . USE_SOURCE_PERMISSIONS)
    _syllable_links(${A_PREFIX} ${A_LINKS})
  endif()
  syllable_port_register(${name})
endfunction()

# glibc 2.7, built by the toolchain into its sysroot, installed in the Syllable
# layout (/system/resources/glibc/2.7) without headers, static libraries or
# debug info.  The kernel's loader searches /system/libraries first, so each
# shared library is linked there, as Syllable's package index does.
set(SYLLABLE_GLIBC_PREFIX system/resources/glibc/2.7)
set(_glibc_src ${SYLLABLE_SYSROOT}/${SYLLABLE_GLIBC_PREFIX})
set(_glibc_dest ${CMAKE_BINARY_DIR}/ports/glibc/dest)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/ports/glibc/stamp
  COMMAND ${CMAKE_COMMAND} -E rm -rf ${_glibc_dest}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${_glibc_dest}
  COMMAND rsync -a --exclude include --exclude "*.a" --exclude "*.o" ${_glibc_src}/ ${_glibc_dest}/
  COMMAND ${PROJECT_SOURCE_DIR}/cmake/scripts/strip-tree.sh ${CMAKE_STRIP} ${_glibc_dest}
  COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/ports/glibc/stamp
  COMMENT "Preparing glibc 2.7")
add_custom_target(glibc ALL DEPENDS ${CMAKE_BINARY_DIR}/ports/glibc/stamp)
syllable_port_register(glibc)
install(DIRECTORY ${_glibc_dest}/ DESTINATION ${SYLLABLE_GLIBC_PREFIX} USE_SOURCE_PERMISSIONS)
file(GLOB _glibc_libs RELATIVE ${_glibc_src}/lib ${_glibc_src}/lib/lib*.so.*)
# /system/libraries may not exist yet: on a fresh stage this runs before Layout
install(CODE "file(MAKE_DIRECTORY \$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/system/libraries)")
foreach(lib ${_glibc_libs})
  install(CODE "file(CREATE_LINK /boot/${SYLLABLE_GLIBC_PREFIX}/lib/${lib}
    \$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/system/libraries/${lib} SYMBOLIC)")
endforeach()

# The GCC runtime programs are linked against (libgcc_s, libstdc++), from the
# compiler that built the system, where the release keeps it
# (/system/resources/gcc/4.1.2/lib), linked from /system/libraries.
set(SYLLABLE_GCCRT_PREFIX system/resources/gcc/${SYLLABLE_COMPILER}/lib)
execute_process(COMMAND ${CMAKE_C_COMPILER} -print-file-name=libgcc_s.so
                OUTPUT_VARIABLE _libgcc_s OUTPUT_STRIP_TRAILING_WHITESPACE)
get_filename_component(_gccrt_dir ${_libgcc_s} REALPATH)
get_filename_component(_gccrt_dir ${_gccrt_dir} DIRECTORY)
file(GLOB _gccrt_files ${_gccrt_dir}/libgcc_s.so* ${_gccrt_dir}/libstdc++.so*)
set(_gccrt_dest ${CMAKE_BINARY_DIR}/ports/gccrt/dest)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/ports/gccrt/stamp
  COMMAND ${CMAKE_COMMAND} -E rm -rf ${_gccrt_dest}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${_gccrt_dest}
  COMMAND cp -a ${_gccrt_files} ${_gccrt_dest}/
  COMMAND ${PROJECT_SOURCE_DIR}/cmake/scripts/strip-tree.sh ${CMAKE_STRIP} ${_gccrt_dest}
  COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/ports/gccrt/stamp
  DEPENDS ${_gccrt_files}
  COMMENT "Preparing the GCC ${SYLLABLE_COMPILER} runtime")
add_custom_target(gccrt ALL DEPENDS ${CMAKE_BINARY_DIR}/ports/gccrt/stamp)
syllable_port_register(gccrt)
install(DIRECTORY ${_gccrt_dest}/ DESTINATION ${SYLLABLE_GCCRT_PREFIX} USE_SOURCE_PERMISSIONS)
foreach(lib libgcc_s.so.3 libstdc++.so.6)
  if(EXISTS ${_gccrt_dir}/${lib})
    install(CODE "file(CREATE_LINK /boot/${SYLLABLE_GCCRT_PREFIX}/${lib}
      \$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/system/libraries/${lib} SYMBOLIC)")
  endif()
endforeach()
