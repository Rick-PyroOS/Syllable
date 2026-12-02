# syslogserver: the system log (syslog_server.cpp), the first service init
# starts.  logfiles.cpp is also built on the host by init's unit tests.
syllable_server(syslogserver SOURCES syslog_server.cpp logfiles.cpp SERVICE syslogserver.service KERNEL_DBPRINTF)
install(FILES syslogserver.conf DESTINATION system/config RENAME syslogserver)

# libsyslog: syslog() and friends for Syllable (libsyslog/syslog.c), for
# ported daemons to link before libc (-lsyslog): glibc's own writes to
# /dev/log, which Syllable doesn't have.  Installed for programs built on
# Syllable; the tree's own users link the target.
syllable_static_library(libsyslog OUTPUT_NAME syslog SOURCES libsyslog/syslog.c)
install(TARGETS libsyslog DESTINATION system/development/libraries)

# log: the combined log, with filters (log_tool.cpp): /system/programs/log
syllable_program(syslog_log SOURCES log_tool.cpp OUTPUT_NAME log LIBS libserver libsyllable INSTALL system/programs)
target_include_directories(syslog_log PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)
