# WidgetGallery for libos: every libos widget on one window, built on libos
# (its headers, system/sys/include/os, and libos.so), so it shows libos's
# default fonts (the "Pyro/..." set, os/gui/fontdefaults.h) and later its
# ControlLook.  libsyllable's copy (../../libsyllable/gallery) is not built.
syllable_program(libos_gallery OUTPUT_NAME WidgetGallery
  SOURCES main.cpp application.cpp common.cpp mainwindow.cpp views/view.cpp
          views/bars/view.cpp views/button/view.cpp views/controls/view.cpp views/dates/view.cpp views/fields/view.cpp views/itemlist/view.cpp
          views/table/view.cpp views/grid/view.cpp
          views/tree/view.cpp views/folder/view.cpp
          views/label/view.cpp views/lists/view.cpp views/menus/view.cpp
          views/views/view.cpp
          views/richtext/view.cpp views/code/view.cpp views/tooltips/view.cpp views/notifications/view.cpp views/splitters/view.cpp views/styles/view.cpp views/vectoricons/view.cpp views/animation/view.cpp views/charts/view.cpp views/icons/view.cpp
  OPTIONS -Wall -O2 LIBS libos STRIP INSTALL applications/Demos)
syllable_libos_headers(libos_gallery)
file(GLOB _gallery_icons RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/*)
list(REMOVE_ITEM _gallery_icons resources/icons/icon.svg)
syllable_resources(libos_gallery FILES ${_gallery_icons})
# The application's icon: the windows, the Dock and the file browser get it
# from the registrar as a vector
syllable_app_icon(libos_gallery resources/icons/icon.svg)
syllable_attribute(applications/Demos/WidgetGallery os::Category Demos)
