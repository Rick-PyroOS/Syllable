# init_server: Syllable's init, a message server that starts the services in
# /system/config/services/ in dependency order and keeps them running.  The
# kernel runs /system/programs/init (system/apps/utils/systools/init.c), which
# sets up the root symlinks and execs this; if it can't, the old boot runs.
# (graph.cpp, policy.cpp and shutdown.cpp: the logic, kept free of system
# calls so the unit tests in tests/unit build it on the host: sb unit-test init)
syllable_program(init_server SOURCES init_server.cpp graph.cpp policy.cpp shutdown.cpp
  LIBS libserver libsyllable INSTALL system/servers)
target_include_directories(init_server PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)

# service: list, start, stop and restart services from a shell (a client of
# init through os::ServiceManager, libsyllable)
syllable_program(service SOURCES service.cpp
  LIBS libsyllable INSTALL system/programs)
target_include_directories(service PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)

# The service files (one per service, "key = value")
file(GLOB _services ${CMAKE_CURRENT_SOURCE_DIR}/services/*)
install(FILES ${_services} DESTINATION system/config/services)
install(DIRECTORY DESTINATION system/config/services/local)

# init_test: the in-image integration tests (tests/image).  Built with the
# tree but never installed: it, the test services in tests/image/overlay and
# the test servers (test_gui_server here, example_server in ../example) go
# into the test overlay (the test-overlay target), which sb init-test copies
# into a copy of the image for one test boot.
syllable_program(init_test SOURCES tests/image/init_test.cpp LIBS libserver libsyllable)
target_include_directories(init_test PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include
  ${SYLLABLE_SOURCE_DIR}/system/sys/servers/example)
syllable_test_overlay(system/tests/init_test TARGET init_test)
file(GLOB _test_services ${CMAKE_CURRENT_SOURCE_DIR}/tests/image/overlay/system/config/services/*)
foreach(f ${_test_services})
  get_filename_component(n ${f} NAME)
  syllable_test_overlay(system/config/services/${n} FILE ${f})
endforeach()
# runs init_test in the shutdown tests' bootmode=legacy boot (no init_server)
syllable_test_overlay(system/index/tasks/start/zz-init-test
  FILE tests/image/overlay/system/index/tasks/start/zz-init-test)
syllable_server(test_gui_server SOURCES tests/image/test_gui_server.cpp
  SERVICE tests/image/test-gui-server.service TEST_ONLY)
