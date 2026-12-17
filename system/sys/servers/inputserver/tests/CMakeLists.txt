# GlobalShortcutDemo: registers global shortcuts with the input server's
# shortcuts filter and prints when they fire (globalshortcut_demo.cpp).
# Always built, so os::GlobalShortcuts keeps compiling; SYLLABLE_TESTS=ON
# (sb configure -DSYLLABLE_TESTS=ON) also puts it on the image, as
# /system/development/tests/GlobalShortcutDemo.
option(SYLLABLE_TESTS "Install the test programs in /system/development/tests" OFF)
set(_install)
if(SYLLABLE_TESTS)
  set(_install INSTALL system/development/tests)
endif()
syllable_program(globalshortcut_demo OUTPUT_NAME GlobalShortcutDemo
  SOURCES globalshortcut_demo.cpp
  OPTIONS -O2 -Wall
  LIBS libsyllable ${_install})
target_include_directories(globalshortcut_demo PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)
