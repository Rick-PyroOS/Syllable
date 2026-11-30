# init_server: Syllable's init, a message server that starts the services in
# /system/config/services/ in dependency order and keeps them running.  The
# kernel runs /system/programs/init (system/apps/utils/systools/init.c), which
# sets up the root symlinks and execs this; if it can't, the old boot runs.
# (graph.cpp and policy.cpp: the logic, kept free of system calls so the unit
# tests in tests/unit build it on the host: sb unit-test init)
syllable_program(init_server SOURCES init_server.cpp graph.cpp policy.cpp
  LIBS libserver libsyllable INSTALL system/servers)
target_include_directories(init_server PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)

# service: list, start, stop and restart services from a shell
syllable_program(service SOURCES service.cpp
  LIBS libserver libsyllable INSTALL system/programs)
target_include_directories(service PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)

# The service files (one per service, "key = value")
file(GLOB _services ${CMAKE_CURRENT_SOURCE_DIR}/services/*)
install(FILES ${_services} DESTINATION system/config/services)
install(DIRECTORY DESTINATION system/config/services/local)

# init_test: the in-image integration tests (tests/image).  Built with the
# tree but not installed: sb init-test copies it, with the test services in
# tests/image/overlay, into a copy of the image for one test boot.
syllable_program(init_test SOURCES tests/image/init_test.cpp LIBS libserver libsyllable)
target_include_directories(init_test PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)
