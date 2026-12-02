# example_server: the template for a new server (README.md).  A test server:
# it and its service file (example.service -> /system/config/services/example)
# go only into test images (sb init-test), never into a normal image.  A real
# server drops TEST_ONLY.
syllable_server(example_server SOURCES example_server.cpp LIBS libsyslog SERVICE example.service TEST_ONLY)
