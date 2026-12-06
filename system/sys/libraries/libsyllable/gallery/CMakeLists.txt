# WidgetGallery for libsyllable: every libsyllable widget on one window, built
# on libsyllable (system/sys/include/os/...'s libsyllable headers and
# libsyllable.so), so it can be set beside libos's copy (../../libos/gallery,
# installed as WidgetGallery) to compare the two.
syllable_program(libsyllable_gallery OUTPUT_NAME WidgetGallery-libsyllable
  SOURCES main.cpp application.cpp common.cpp mainwindow.cpp views/view.cpp
          views/button/view.cpp views/controls/view.cpp views/dates/view.cpp
          views/label/view.cpp views/lists/view.cpp views/menus/view.cpp
          views/textview/view.cpp views/views/view.cpp
  OPTIONS -Wall -O2 LIBS libsyllable STRIP INSTALL applications/Demos)
file(GLOB _gallery_icons RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/*)
syllable_resources(libsyllable_gallery FILES ${_gallery_icons})
syllable_attribute(applications/Demos/WidgetGallery-libsyllable os::Category Demos)
