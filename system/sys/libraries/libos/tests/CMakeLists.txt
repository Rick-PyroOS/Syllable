# libos's unit tests (the same as libsyllable's) (Google Test, the googletest port): os::JSON
# (with JSONPath and JSON Schema), os::XML (with XPath and validation), the
# containers os::Map, os::UnorderedMap, os::HashMap, os::Stack, os::Queue,
# os::RingBuffer, os::Deque, os::PriorityQueue, os::Set, os::HashSet and
# os::LRUCache, the thread-safe os::ConcurrentQueue and
# os::ConcurrentRingBuffer, os::FuzzyString, os::Directory's static
# Exists() and Create(), os::CallbackList, and os::Looper's callback timers
# and Post(), and os::ItemList's row offsets and selection.
# They need no app server: run them from a Terminal, all or some,
#
#   /system/development/tests/LibosTests
#   /system/development/tests/LibosTests --gtest_filter='XML*'
#   /system/development/tests/LibosTests --gtest_filter='*Map*:Hash*:Stack*:Queue*:RingBuffer*:Deque*:PriorityQueue*:Set*:LRU*:Concurrent*'
#   /system/development/tests/LibosTests --gtest_filter='FuzzyString*'
#
# Always built, so they keep compiling; SYLLABLE_TESTS=ON (sb configure
# -DSYLLABLE_TESTS=ON) also puts them on the image.
option(SYLLABLE_TESTS "Install the test programs in /system/development/tests" OFF)
set(_install)
if(SYLLABLE_TESTS)
  set(_install INSTALL system/development/tests)
endif()
syllable_program(libos_tests OUTPUT_NAME LibosTests
  SOURCES json_test.cpp jsonpath_test.cpp jsonschema_test.cpp
          xml_test.cpp xmlschema_test.cpp
          map_test.cpp hashmap_test.cpp stackqueue_test.cpp ringbuffer_test.cpp
          deque_test.cpp priorityqueue_test.cpp set_test.cpp lrucache_test.cpp
          concurrent_test.cpp
          fuzzystring_test.cpp directory_test.cpp
          looper_callback_test.cpp callbacklist_test.cpp itemlistcore_test.cpp
  OPTIONS -O2 -Wall
  LIBS libos syllable::gtest_main ${_install})

# Google Test's headers by -I, not -isystem (see system/libs/guitest)
set_target_properties(libos_tests PROPERTIES NO_SYSTEM_FROM_IMPORTED ON)

# os::View's on_*() lambda handlers.  Kept out of LibosTests: a View needs a
# Font, and a Font needs an os::Application, which needs the app server.
# gui_test_main.cpp creates the application before running the tests.  Run
# it from a Terminal on the desktop (the app server must be running),
#
#   /system/development/tests/LibosGuiTests
syllable_program(libos_gui_tests OUTPUT_NAME LibosGuiTests
  SOURCES gui_test_main.cpp view_callbacks_test.cpp itemlist_test.cpp itemlist_lists_test.cpp itemlist_icons_test.cpp toast_osd_test.cpp switch_test.cpp splitter_test.cpp svg_raster_test.cpp animate_test.cpp view_show_test.cpp chart_test.cpp
          textarea_test.cpp richtextcontrol_test.cpp codeeditor_test.cpp
          controls_test.cpp tabview_test.cpp tooltip_test.cpp layout_test.cpp dayview_test.cpp menu_test.cpp window_bars_test.cpp toolbar_test.cpp wizard_test.cpp layoutbuilder_test.cpp statefader_test.cpp viewstyle_test.cpp vectorimage_test.cpp
          ../graphics/tests/host/textengine_test.cpp
          ../graphics/tests/host/textengine_rich_test.cpp
          ../graphics/tests/host/textmarkdown_test.cpp
  OPTIONS -O2 -Wall
  LIBS libos syllable::cairo syllable::gtest ${_install})

# graphics::TextEngine's benchmark (the host one, built for Pyro): load,
# scroll, type and hit test, with the cache counters.  Needs fonts, not the
# app server.
#
#   /system/development/tests/TextEngineBench 100000
syllable_program(textengine_bench OUTPUT_NAME TextEngineBench
  SOURCES ../graphics/tests/host/textengine_bench.cpp
  OPTIONS -O2 -Wall
  LIBS libos syllable::cairo ${_install})

set_target_properties(libos_gui_tests PROPERTIES NO_SYSTEM_FROM_IMPORTED ON)
