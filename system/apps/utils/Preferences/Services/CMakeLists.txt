# Services preferences: start, stop and configure init_server's services
# (a client of init_server through os::ServiceManager, <util/servicemanager.h>)
syllable_program(prefs_services OUTPUT_NAME Services SOURCES main.cpp services_window.cpp
  LIBS libserver libsyllable STRIP INSTALL applications/preferences)
syllable_resources(prefs_services FILES icon48x48.png)
