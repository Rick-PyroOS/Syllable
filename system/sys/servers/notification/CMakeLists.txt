# The registrar: file types and the application registry
syllable_program(registrar SOURCES registrar.cpp OPTIONS -fexceptions
  LIBS libserver_dbprintf libserver libos INSTALL system STRIP OPTIONS -std=c++11)
