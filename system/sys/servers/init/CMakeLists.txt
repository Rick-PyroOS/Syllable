# init_server: Syllable's init, a message server that starts the services in
# /system/config/services/ in dependency order and keeps them running.  The
# kernel runs /system/programs/init (system/apps/utils/systools/init.c), which
# sets up the root symlinks and execs this; if it can't, the old boot runs.
syllable_program(init_server SOURCES init_server.cpp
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
