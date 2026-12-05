# Font preferences
syllable_program(prefs_font OUTPUT_NAME Font SOURCES main.cpp mainwindow.cpp
  LIBS libsyllable STRIP INSTALL applications/preferences)
# The default button's fonts: os/gui/fontdefaults.h, the one place they are set
# (the appserver and libos use it too).  libos's header, included by path.
target_include_directories(prefs_font PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include/os/gui)
syllable_resources(prefs_font FILES icon48x48.png)
syllable_catalogs(prefs_font NAME Font DIR resources LANGS da de el es fr hu nl pt-br ru sv EMBED)
