# usbkeyboard: add-on
# Converted from its Makefile (Neovim: Convert to CMakeLists.txt). Check it, then
# add_subdirectory() it from the CMakeLists.txt above if that doesn't yet.
# -I../../../server in the Makefile was the old tree layout; ../../server is the server here.

syllable_plugin(inputserver_usbkeyboard SOURCES keyboard.cpp
  INCLUDES ${SYLLABLE_SOURCE_DIR}/system/sys/include ${CMAKE_CURRENT_SOURCE_DIR}/../../server LIBS libinputserver libsyllable
  INSTALL system/drivers/servers/inputserver/devices
  OUTPUT_NAME usbkeyboard
)
