# libos's unit tests (the same as libsyllable's) (Google Test, the googletest port): os::JSON
# (with JSONPath and JSON Schema), os::XML (with XPath and validation), the
# containers os::Map, os::UnorderedMap, os::HashMap, os::Stack, os::Queue,
# os::RingBuffer, os::Deque, os::PriorityQueue, os::Set, os::HashSet and
# os::LRUCache, the thread-safe os::ConcurrentQueue and
# os::ConcurrentRingBuffer, os::FuzzyString, os::Directory's static
# Exists() and Create(), os::CallbackList, and os::Looper's callback timers
# and Post().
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
          looper_callback_test.cpp callbacklist_test.cpp
  OPTIONS -O2 -Wall
  LIBS libos syllable::gtest_main ${_install})

# Google Test's headers by -I, not -isystem (see system/libs/guitest)
set_target_properties(libos_tests PROPERTIES NO_SYSTEM_FROM_IMPORTED ON)
