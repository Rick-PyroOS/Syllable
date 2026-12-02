# libserver: the base library Syllable's servers are built on (init_server's
# protocol, the "key = value" parser, os::ServerCore with os::Server and
# os::GuiServer, SERVER_MAIN(), the system log's format and os::ServerLog).
# Static for now, so init and the servers don't depend on a new shared
# library at boot.  Headers:
# system/sys/include/servers/libserver/.  (servercore.cpp, config.cpp and
# log.cpp are also built on the host by init's unit tests.)
syllable_static_library(libserver SOURCES protocol.c config.cpp servercore.cpp server.cpp guiserver.cpp
  log.cpp serverlog.cpp)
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
