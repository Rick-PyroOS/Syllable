syllable_library(assistant_file SONAME file.so SOURCES provider.cpp OPTIONS
                 -ffast-math LIBS libos STRIP INSTALL
                 system/extensions/assistant)

