# libserver: the base library Syllable's servers are built on (init_server's
# protocol, the "key = value" parser, os::ServerCore with os::Server and
# os::GuiServer, SERVER_MAIN(), the system log's format and os::ServerLog),
# and the supervision code init_server and loginserver share (os::Supervisor
# and the service files, dependency graph, restart policy and shutdown
# order: service*.cpp).
# Static for now, so init and the servers don't depend on a new shared
# library at boot.  Headers:
# system/sys/include/servers/libserver/.  (servercore.cpp, config.cpp and
# log.cpp are also built on the host by init's unit tests, and so are
# service*.cpp and supervisor.cpp.)
set(_libserver_sources protocol.c config.cpp servercore.cpp server.cpp guiserver.cpp
  log.cpp serverlog.cpp servicegraph.cpp servicepolicy.cpp serviceshutdown.cpp supervisor.cpp)
syllable_static_library(libserver SOURCES ${_libserver_sources})
target_include_directories(libserver PUBLIC ${SYLLABLE_SOURCE_DIR}/system/sys/include)
target_compile_options(libserver PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fexceptions>)

# libserver_dbprintf: dbprintf() for the system servers, into their own log
# (dbprintf.cpp says how).  A library of its own: only a server linked with
# it gets it (syllable_server() adds it; the appserver, mediaserver,
# registrar, dlogin and inputserver name it).  -u dbprintf makes the linker
# take it even when the server never calls dbprintf itself (libsyllable
# does, and so do the add-ons).
syllable_static_library(libserver_dbprintf SOURCES dbprintf.cpp)
target_include_directories(libserver_dbprintf PUBLIC ${SYLLABLE_SOURCE_DIR}/system/sys/include)
target_link_libraries(libserver_dbprintf PUBLIC libserver)
target_link_options(libserver_dbprintf INTERFACE "-Wl,-u,dbprintf")

# The same two for servers built on libos (the appserver): compiled against
# libos's headers (system/sys/include/os), so a libos server never pulls in
# libsyllable's view of os::Looper, os::Application...
syllable_static_library(libserver_os SOURCES ${_libserver_sources})
syllable_libos_headers(libserver_os)
target_include_directories(libserver_os PUBLIC ${SYLLABLE_SOURCE_DIR}/system/sys/include)
target_compile_options(libserver_os PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fexceptions>)

syllable_static_library(libserver_os_dbprintf SOURCES dbprintf.cpp)
syllable_libos_headers(libserver_os_dbprintf)
target_include_directories(libserver_os_dbprintf PUBLIC ${SYLLABLE_SOURCE_DIR}/system/sys/include)
target_link_libraries(libserver_os_dbprintf PUBLIC libserver_os)
target_link_options(libserver_os_dbprintf INTERFACE "-Wl,-u,dbprintf")
