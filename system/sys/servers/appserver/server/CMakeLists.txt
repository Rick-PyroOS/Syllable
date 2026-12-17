# The appserver: windows, drawing, fonts, and the input the input server sends
# it (it has no input drivers of its own).  VESA graphics are built in;
# hardware video drivers are add-ons (drivers/video).  Built on libos (its
# headers, system/sys/include/os, and cairo through graphics_cairo.cpp);
# applications on either libos or libsyllable talk to it.
syllable_program(appserver
  SOURCES ddriver.cpp ddline.cpp ddmemory.cpp event.cpp vesadrv.cpp server.cpp input.cpp
          config.cpp keyboard.cpp sapplication.cpp swindow.cpp
          layer.cpp toplayer.cpp compositor.cpp metrics.cpp cursoroverlay.cpp render.cpp bitmap.cpp crdtrans.cpp sfont.cpp fontnode.cpp
          wndborder.cpp desktop.cpp winselect.cpp sprite.cpp clipboard.cpp
          windowdecorator.cpp defaultdecorator.cpp graphics_cairo.cpp cursors.cpp
  OPTIONS -fexceptions -ffast-math -O2
  LIBS syllable::freetype libserver_os_dbprintf libserver_os libos syllable::cairo m
  INSTALL system STRIP)
syllable_libos_headers(appserver)

# <servers/inputserver/...> and <servers/libserver/...>
target_include_directories(appserver PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)
# libos's private pangosupport.h (graphics_cairo.cpp shares libos's Pango
# font map, lock and font options)
target_include_directories(appserver PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/libraries/libos/graphics)
