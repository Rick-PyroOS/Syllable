# theme: show or switch the colour theme (system/other/themes) from a shell
syllable_program(libos_theme OUTPUT_NAME theme
  SOURCES theme.cpp
  OPTIONS -Wall -O2 LIBS libos STRIP INSTALL system/programs)
syllable_libos_headers(libos_theme)
