# shortcuts: input server filter add-on for global (system-wide) keyboard
# shortcuts.  Processes register chords with the IS_*_SHORTCUT* requests
# (<servers/inputserver/protocol.h>; client: os::GlobalShortcuts in
# <servers/inputserver/globalshortcuts.h>).  Enabled by default (server/settings.h).
syllable_plugin(inputserver_shortcuts SOURCES shortcuts.cpp INCLUDES ${SYLLABLE_SOURCE_DIR}/system/sys/include
  LIBS libinputserver libsyllable
  INSTALL system/drivers/servers/inputserver/filters
  OUTPUT_NAME shortcuts
)
