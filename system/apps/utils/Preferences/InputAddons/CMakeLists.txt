# Input Add-ons preferences: turn the input server's devices, input methods
# and filters on or off (a client of the input server through
# os::AddonManager, <servers/inputserver/addonmanager.h>, in libinputserver)
syllable_program(prefs_inputaddons OUTPUT_NAME InputAddons SOURCES main.cpp addons_window.cpp
  LIBS libinputserver libsyllable STRIP INSTALL applications/preferences)
target_include_directories(prefs_inputaddons PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)
syllable_resources(prefs_inputaddons FILES icon48x48.png)
