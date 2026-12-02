# The registrar: file types and the application registry
syllable_program(registrar SOURCES registrar.cpp OPTIONS -fexceptions
  LIBS libserver_dbprintf libserver libsyllable INSTALL system STRIP)
