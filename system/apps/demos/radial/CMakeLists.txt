# Radial: a ring-shaped pie menu window, for testing os::Window::SetShapeMask()
# (soft-edged shapes from an image's alpha) and os::Region::Sector() (libos)
syllable_program(radial OUTPUT_NAME Radial SOURCES main.cpp
  OPTIONS -O2 -Wall LIBS libos INSTALL applications/Demos)
syllable_libos_headers(radial)
syllable_resources(radial FILES icon48x48.png)
syllable_attribute(applications/Demos/Radial os::Category Demos)
