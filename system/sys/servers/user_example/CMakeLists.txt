# user_example_server: the template for a user server (README.md), one per
# logged-in user (os::Server( name, Server::PER_USER ), port
# l:user_example:<uid>).  SESSION: its service file goes in
# /system/config/session, not init's /system/config/services.
# Installed in normal images for now, so it can be tried by hand in QEMU
# (nothing starts it); make it TEST_ONLY once loginserver starts it and an
# image test covers it.
syllable_server(user_example_server SOURCES user_example_server.cpp
  SERVICE user_example.service SESSION)

# user_example: its client, and the template for reaching a user server
# with os::ServerLink( name, service, ServerLink::PER_USER )
syllable_program(user_example SOURCES user_example.cpp
  LIBS libserver libos INSTALL system/programs)
target_include_directories(user_example PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)
