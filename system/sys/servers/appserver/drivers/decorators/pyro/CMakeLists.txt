# Pyro window decorator (appserver add-on): drawn with cairo and Pango, its
# button glyphs SVGs (libos's graphics::SVGImage) from the theme, /system/config/themes/<theme>/
# buttons (system/other/themes).  Built on libos, as the appserver is.
syllable_plugin(pyro_decorator OUTPUT_NAME Pyro SOURCES PyroDecorator.cpp
  INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../../server
           ${SYLLABLE_SOURCE_DIR}/system/sys/include        # <servers/...>
           ${SYLLABLE_SOURCE_DIR}/system/sys/libraries/libos/graphics	# libos's private pangosupport.h
  LIBS libos syllable::cairo
  INSTALL system/drivers/appserver/decorators)
