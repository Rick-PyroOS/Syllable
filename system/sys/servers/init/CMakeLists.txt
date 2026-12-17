# init_server: Syllable's init, a message server that starts the services in
# /system/config/services/ in dependency order and keeps them running.  The
# kernel runs /system/programs/init (system/apps/utils/systools/init.c), which
# sets up the root symlinks and execs this; if it can't, the old boot runs.
# (The supervision itself, starting, restarting and stopping services, is
# libserver's os::Supervisor, which loginserver uses too; its logic, the
# service files, graph, restart policy and shutdown order, is kept free of
# system calls so the unit tests in tests/unit build it on the host: sb
# unit-test init.  logbuffer.cpp is init's, tested the same way.
# initlog.cpp: the log pipes and the records' delivery to syslogserver;
# ../syslog/logfiles.cpp writes what syslogserver didn't get at power off.)
syllable_program(init_server SOURCES init_server.cpp
  logbuffer.cpp initlog.cpp ../syslog/logfiles.cpp
  LIBS libserver libsyllable INSTALL system/servers)
target_include_directories(init_server PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)

# service: list, start, stop and restart services from a shell (a client of
# init through os::ServiceManager, libsyllable)
syllable_program(service SOURCES service.cpp
  LIBS libserver libsyllable INSTALL system/programs)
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
syllable_program(init_test SOURCES tests/image/init_test.cpp LIBS libserver libsyllable libsyslog)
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
# dbprintf_test: the test-dbprintf and test-dbprintf-copy services (their
# files are in tests/image/overlay): dbprintf() into a server's own log
syllable_server(dbprintf_test SOURCES tests/image/dbprintf_test.cpp TEST_ONLY)
# syslog_test: syslog() from plain C, linked with libsyslog as a ported
# daemon would be (the system log tests)
syllable_program(syslog_test SOURCES tests/image/syslog_test.c LIBS libsyslog)
syllable_test_overlay(system/tests/syslog_test TARGET syslog_test)
