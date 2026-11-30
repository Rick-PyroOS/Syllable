# SyslogDemo: how an application logs to the system log (README.md):
# os::ServerLog (libserver) and syslog() (libsyslog, linked before libc so
# its syslog() is the one used).  Installed with the other demos, on every
# image: /applications/Demos/SyslogDemo.
syllable_program(syslogdemo OUTPUT_NAME SyslogDemo SOURCES main.cpp demo_window.cpp syslog_c.c
  OPTIONS -Wall LIBS libsyslog libserver libsyllable INSTALL applications/Demos)
syllable_resources(syslogdemo FILES icon48x48.png)
syllable_attribute(applications/Demos/SyslogDemo os::Category Demos)
