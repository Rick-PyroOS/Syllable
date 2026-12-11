# libos's development headers (/system/development/headers/os): libsyllable's
# plus the cairo graphics stack.  libsyllable's stay in
# /system/development/headers (system/sys/include/syllable); a program built
# on libos puts -I/system/development/headers/os first.
install(DIRECTORY ./ DESTINATION system/development/headers/os USE_SOURCE_PERMISSIONS
  PATTERN Makefile EXCLUDE PATTERN CMakeLists.txt EXCLUDE PATTERN README EXCLUDE PATTERN CVS EXCLUDE)
