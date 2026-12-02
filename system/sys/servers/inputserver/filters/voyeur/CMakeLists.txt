# voyeur: add-on
# Converted from its Makefile (Neovim: Convert to CMakeLists.txt). Check it, then
# add_subdirectory() it from the CMakeLists.txt above if that doesn't yet.

syllable_plugin(inputserver_voyeur SOURCES voyeur.cpp voyeurwindow.cpp INCLUDES ${SYLLABLE_SOURCE_DIR}/system/sys/include DEFINES __ENABLE_DEBUG__
  LIBS libinputserver libsyllable
  INSTALL system/drivers/servers/inputserver/filters
  OUTPUT_NAME voyeur
)
