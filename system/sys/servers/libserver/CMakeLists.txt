# libserver: the base library Syllable's servers are built on (init_server's
# protocol, the "key = value" parser, os::Server).  Static for now, so init
# and the servers don't depend on a new shared library at boot.  Headers:
# system/sys/include/servers/libserver/.
syllable_static_library(libserver SOURCES protocol.c config.cpp server.cpp)
target_include_directories(libserver PUBLIC ${SYLLABLE_SOURCE_DIR}/system/sys/include)
target_compile_options(libserver PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fexceptions>)
