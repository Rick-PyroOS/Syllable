# Assistant and its provider plugins are C++11.  Set before any target is
# created: CMAKE_CXX_STANDARD only seeds targets made after it, here and in
# the subdirectories.
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

syllable_program(assistant SOURCES main.cpp common.cpp application.cpp
                 settings.cpp provider_thread.cpp mainwindow.cpp top_view.cpp
                 OPTIONS -O2 -Wall -fexceptions LIBS libos INSTALL
                 system/programs)
syllable_libos_headers(assistant)

file(GLOB _png RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/images
     ${CMAKE_CURRENT_SOURCE_DIR}/images/*.png)
     
syllable_resources(assistant FILES ${_png})
syllable_attribute(system/programs/assistant os::Category "System Tools")

add_subdirectory(providers)

