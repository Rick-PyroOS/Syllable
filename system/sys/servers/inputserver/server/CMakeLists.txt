# server: program
# Converted from its Makefile (Neovim: Convert to CMakeLists.txt). Check it, then
# add_subdirectory() it from the CMakeLists.txt above if that doesn't yet.
# TODO(make): subdirectory <undef:SUBDIRS> (not found)
# TODO(make): set outside the Makefile, so left empty here: $(PYRO_SRC)

# The add-on base classes (InputServerDevice/Filter/Method) live in
# ../libinputserver, shared with the add-ons.
syllable_program(inputserver SOURCES inputserver.cpp inputnode.cpp offlinewindow.cpp defaultkeymap.cpp keymap.cpp keyboard.cpp
  DEFINES __ENABLE_DEBUG__ LIBS libinputserver libserver_dbprintf libserver libsyllable INSTALL system/servers)

target_include_directories(inputserver PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)

