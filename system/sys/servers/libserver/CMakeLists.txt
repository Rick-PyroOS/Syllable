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
