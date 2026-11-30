# Unit tests for init_server's logic (../../graph.cpp, ../../policy.cpp) and
# libserver's ServerConfig, built with the host's compiler as C++98: a
# project of its own, not part of the Syllable (cross) build.
#
#   sb unit-test init                      (in the build container, GCC)
#   cmake -S . -B /tmp/init-unit && cmake --build /tmp/init-unit \
#     && /tmp/init-unit/init_unit_tests     (on the Mac, clang)
#
# init_unit_tests [FILTER]: only the tests whose name contains FILTER.
cmake_minimum_required(VERSION 3.10)
project(init_unit_tests C CXX)

set(INIT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(SYS_DIR ${INIT_DIR}/../..)

add_executable(init_unit_tests
  main.cpp test_config.cpp test_graph.cpp test_policy.cpp
  ${INIT_DIR}/graph.cpp ${INIT_DIR}/policy.cpp
  ${SYS_DIR}/servers/libserver/config.cpp ${SYS_DIR}/servers/libserver/protocol.c)
# stubs/ first: <atheos/types.h> and <syllable/messages.h> without the
# Syllable header tree (its libc headers would shadow the host's)
target_include_directories(init_unit_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs ${SYS_DIR}/include ${INIT_DIR})
set_target_properties(init_unit_tests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(init_unit_tests PRIVATE -Wall -Wextra -Werror)

enable_testing()
add_test(NAME init_unit_tests COMMAND init_unit_tests)
