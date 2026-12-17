# loginwindow: Pyro's login screen, on libos.  loginserver runs it as its
# "login-window" service (LOGIN_WINDOW_EXEC in loginserver.h): it shows the
# users, asks for the password and sends it to loginserver
# (LOGIN_AUTHENTICATE), then quits when loginserver accepts it.  dlogin
# (../dlogin) is still the login window of the old boot (bootmode=legacy).
syllable_program(loginwindow
  SOURCES main.cpp loginwindow.cpp loginview.cpp usersettings.cpp
  OPTIONS -Wall -O2
  # <servers/libserver/protocol.h> (LOGIN_AUTHENTICATE)
  INCLUDES ${SYLLABLE_SOURCE_DIR}/system/sys/include
  LIBS libos STRIP INSTALL system/programs)
syllable_libos_headers(loginwindow)
