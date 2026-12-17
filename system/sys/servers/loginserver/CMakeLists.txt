# loginserver: authentication, the session, and each user's session services
# (M6a; loginserver.h).  loginwindow (system/apps/utils/loginwindow) is its login
# window.  Its service file goes in /system/config/services; the session
# service files it reads at login are in session/ (installed in
# /system/config/session/, next to the user servers' from
# syllable_server( ... SESSION )).
syllable_server(loginserver SOURCES loginserver.cpp auth.cpp
  SERVICE loginserver.service OPTIONS -fexceptions LIBS crypt)

# The session services every user gets (desktop: the desktop, which starts
# the Dock and the user's startup programs, for now)
file(GLOB _session ${CMAKE_CURRENT_SOURCE_DIR}/session/*)
install(FILES ${_session} DESTINATION system/config/session)
