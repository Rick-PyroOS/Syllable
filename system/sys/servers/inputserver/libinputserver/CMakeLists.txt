# libinputserver: the input server add-on API (InputServerDevice,
# InputServerFilter, InputServerMethod and InputServerHost, the calls they make
# into the server). The server and every add-on link it, so filters, methods
# and devices can be built outside the server's tree: include
# <servers/inputserver/inputserverfilter.h> (and friends), link
# -linputserver -lsyllable, export init_isf_addon() / init_ism_addon() /
# init_isd_addon(), and copy the add-on to
# /system/drivers/servers/inputserver/{filters,methods,devices}.

syllable_library(libinputserver SONAME libinputserver.so.1
  SOURCES inputserverhost.cpp inputserverdevice.cpp inputserverfilter.cpp inputservermethod.cpp
          addonmanager.cpp
  INCLUDES ${SYLLABLE_SOURCE_DIR}/system/sys/include
  LIBS libsyllable
  LINKS libinputserver.so    # -linputserver for the native compilers
  INSTALL system/libraries STRIP)
