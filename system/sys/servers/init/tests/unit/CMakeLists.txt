# Unit tests for the supervision logic init_server and loginserver share
# (libserver's servicegraph.cpp, servicepolicy.cpp, serviceshutdown.cpp, and
# os::Supervisor itself in supervisor.cpp, with real child processes),
# init's ../../logbuffer.cpp, libserver's ServerConfig,
# LogRing (dbprintf()'s queue), the servers' debug switch (debug.h),
# ServerCore and the system log's format (log.cpp), syslogserver's files
# (../../../syslog/logfiles.cpp), and libsyllable's ServiceInfo (init's
# protocol on both sides), built with the
# host's compiler as C++98: a project of its own, not part of the Syllable
# (cross) build.  ServerCore and ServiceInfo use os::Message:
# stubs/util/message.h stands in for it.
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
  main.cpp test_config.cpp test_graph.cpp test_policy.cpp test_servercore.cpp test_serviceinfo.cpp
  test_shutdown.cpp test_log.cpp test_logbuffer.cpp test_logring.cpp test_serverdebug.cpp test_supervisor.cpp
  ${SYS_DIR}/libraries/libserver/servicegraph.cpp ${SYS_DIR}/libraries/libserver/servicepolicy.cpp
  ${SYS_DIR}/libraries/libserver/serviceshutdown.cpp ${SYS_DIR}/libraries/libserver/supervisor.cpp
  ${INIT_DIR}/logbuffer.cpp
  ${SYS_DIR}/libraries/libserver/log.cpp ${SYS_DIR}/servers/syslog/logfiles.cpp
  ${SYS_DIR}/libraries/libserver/config.cpp ${SYS_DIR}/libraries/libserver/protocol.c
  ${SYS_DIR}/libraries/libserver/servercore.cpp ${SYS_DIR}/libraries/libsyllable/util/serviceinfo.cpp)
# stubs/ first: <atheos/types.h>, <atheos/msgport.h>, <syllable/messages.h>, <util/message.h>
# and <util/serviceinfo.h> without the Syllable header tree (its libc
# headers would shadow the host's)
target_include_directories(init_unit_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/stubs ${SYS_DIR}/include ${INIT_DIR})
set_target_properties(init_unit_tests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(init_unit_tests PRIVATE -Wall -Wextra -Werror)

# test_logring.cpp: several writer threads at once
find_package(Threads REQUIRED)
target_link_libraries(init_unit_tests PRIVATE Threads::Threads)

enable_testing()
add_test(NAME init_unit_tests COMMAND init_unit_tests)
