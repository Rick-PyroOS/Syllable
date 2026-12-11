# Webster: the WebKit browser (Applications/Webster, with its libraries in
# Applications/Webster/lib, as the release has it).
#
# WebKit generates sources into its own tree and has its own Makefiles
# (Makefile.syllable), so the tree is copied into the build directory and built
# there with them, using the cross compilers: JavaScriptCore, WebCore, WebView,
# then the browser (ABrowse_NG).  Its libraries are the static ports (ICU,
# libxml2, SQLite, cURL, OpenSSL) plus the tree's libsyllable, libpthread, libdl.
set(_web ${CMAKE_CURRENT_BINARY_DIR}/webster)
set(_lib ${CMAKE_CURRENT_BINARY_DIR}/lib)     # -l names the Makefiles use
set(_bin ${CMAKE_CURRENT_BINARY_DIR}/bin)     # g++/gcc/strip they call by name
set(_cross ${_cross_bin}/i586-pc-syllable)
file(MAKE_DIRECTORY ${_lib} ${_bin})
foreach(tool gcc g++ strip)
  set(real ${_cross}-${tool})
  set(flags "")
  if(NOT tool STREQUAL "strip")         # the libraries' directories, as in CC/CXX
    set(flags "-L${_lib} -L${SYLLABLE_STAGING}/lib ")
  endif()
  if(tool STREQUAL "g++")                # see CXX below
    string(PREPEND flags "-Wno-narrowing -Werror=return-type -fno-strict-aliasing ")
  elseif(tool STREQUAL "gcc")
    string(PREPEND flags "-fno-strict-aliasing ")
  endif()
  file(WRITE ${_bin}/${tool} "#!/bin/sh\nexec ${real} ${flags}\"$@\"\n")
  file(CHMOD ${_bin}/${tool} PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
endforeach()

set(_env ${CMAKE_COMMAND} -E env --unset=TARGET
  PATH=${_bin}:${SYLLABLE_HOST_DIR}/bin:${SYLLABLE_TOOL_PATH}:${_cross_bin}:$ENV{PATH}
  # -fno-strict-aliasing: 2008 WebKit type-puns all over (e.g. QualifiedName's
  # hashComponents reads a struct of pointers as uint16_t).  GCC 9 drops the
  # stores it thinks nothing reads, so QNameHash::hash hashed uninitialised
  # stack, the name table lost entries on rehash, and Webster crashed in
  # HTMLNames::init.  WebKit's own ports built with this flag for years.
  "CC=${_cross}-gcc -fno-strict-aliasing -L${_lib} -L${SYLLABLE_STAGING}/lib"
  # -Wno-narrowing: 2008 WebKit narrows constants in braced initializers all
  # over (tables of UChar32, ints...), which C++11 and later (GCC 9.5's
  # default gnu++14) make an error.  The values are the intended bit patterns.
  # -Werror=return-type: see cmake/Syllable.cmake (a missing return makes
  # GCC 8+ run on into the next function)
  "CXX=${_cross}-g++ -Wno-narrowing -Werror=return-type -fno-strict-aliasing -L${_lib} -L${SYLLABLE_STAGING}/lib"
  CPLUS_INCLUDE_PATH=${SYLLABLE_HEADERS}:${SYLLABLE_STAGING}/include:${SYLLABLE_STAGING}/include/libxml2
  C_INCLUDE_PATH=${SYLLABLE_HEADERS}:${SYLLABLE_STAGING}/include:${SYLLABLE_STAGING}/include/libxml2
  "CFLAGS=-include stddef.h")    # gperf 3.1's tables use size_t (Webster had gperf 3.0)

ExternalProject_Add(webster
  SOURCE_DIR ${_web}
  # rsync (the tree has symbolic links, which copy_directory cannot copy), on
  # every build so edits reach the copy; it keeps mtimes, so make rebuilds only
  # what changed.  Note: generated sources are made only when DerivedSources is
  # missing; after editing a grammar or .in file, delete DerivedSources there.
  DOWNLOAD_COMMAND ""
  UPDATE_COMMAND rsync -a --exclude CMakeLists.txt --exclude objs/ --exclude DerivedSources/
                 ${CMAKE_CURRENT_SOURCE_DIR}/ ${_web}/
  BUILD_IN_SOURCE ON
  DEPENDS icu libxml2 sqlite curl openssl libpng libjpeg zlib libsyllable libpthread libdl hosttools
  CONFIGURE_COMMAND
           # the tree's libraries under the names the Makefiles link
           ${CMAKE_COMMAND} -E create_symlink $<TARGET_FILE:libsyllable> ${_lib}/libsyllable.so
   COMMAND ${CMAKE_COMMAND} -E create_symlink $<TARGET_FILE:libpthread> ${_lib}/libpthread.so
   COMMAND ${CMAKE_COMMAND} -E create_symlink ${SYLLABLE_STAGING}/lib/libsicudata.a ${_lib}/libicudata.a
  # Generated sources first, in their own make runs: generated in the same run,
  # make has already chosen its built-in yacc rule (grammar.y -> grammar.c, as
  # C) before bison writes the .cpp.  -r: only Webster's own rules.
  # -k: keep compiling past a failed file, so one build reports all of a
  # library's errors (the step still fails at the end)
  BUILD_COMMAND ${_env} make -r -C JavaScriptCore -f Makefile.syllable gensources
        COMMAND ${_env} make -r -k -j${SYLLABLE_JOBS} -C JavaScriptCore -f Makefile.syllable
        COMMAND ${_env} make -r -C WebCore -f Makefile.syllable gensources
        COMMAND ${_env} make -r -k -j${SYLLABLE_JOBS} -C WebCore -f Makefile.syllable
        COMMAND ${_env} make -r -k -j${SYLLABLE_JOBS} -C WebView
        COMMAND ${_env} make -r -k -j${SYLLABLE_JOBS} -C ABrowse_NG
  INSTALL_COMMAND ""
  BUILD_BYPRODUCTS ${_web}/ABrowse_NG/Webster
  LOG_BUILD ON LOG_OUTPUT_ON_FAILURE ON)

# Stripped, as the Makefiles' install -s did (libwebcore ~18 MB -> ~8 MB), into
# a copy so the build tree keeps its timestamps and make relinks nothing.  With
# SYLLABLE_DEBUG_INFO they are installed as built, for the debugger.
set(_webster_files ${_web}/ABrowse_NG/Webster ${_web}/JavaScriptCore/objs/libjavascriptcore.so.1
                   ${_web}/WebCore/objs/libwebcore.so.1 ${_web}/WebView/libwebview.so.1)
if(SYLLABLE_DEBUG_INFO)
  set(_inst ${_webster_files})
else()
  set(_stripped ${CMAKE_CURRENT_BINARY_DIR}/stripped)
  set(_inst)
  set(_strip_commands COMMAND ${CMAKE_COMMAND} -E make_directory ${_stripped})
  foreach(f ${_webster_files})
    get_filename_component(n ${f} NAME)
    list(APPEND _inst ${_stripped}/${n})
    list(APPEND _strip_commands COMMAND ${CMAKE_STRIP} -o ${_stripped}/${n} ${f})
  endforeach()
  ExternalProject_Add_Step(webster strip ${_strip_commands}
    DEPENDEES build DEPENDERS install BYPRODUCTS ${_inst} COMMENT "Stripping Webster")
endif()
list(GET _inst 0 _webster_bin)
list(SUBLIST _inst 1 -1 _webster_libs)
install(PROGRAMS ${_webster_bin} DESTINATION applications/Webster)
install(PROGRAMS ${_webster_libs} DESTINATION applications/Webster/lib)
syllable_attribute(applications/Webster/Webster os::Category Internet)
