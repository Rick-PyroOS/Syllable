set(SOURCES)

syllable_library(libnotification SONAME libnotification.so.1
SOURCES ${SOURCES}
OPTIONS -fexceptions -O2
LIBS m syllable::cairo libos libpthread libdl
LINKS libos.so
INSTALL system/libraries STRIP)
