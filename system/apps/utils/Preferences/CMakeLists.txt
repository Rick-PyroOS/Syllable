foreach(prefs Appearance DateTime Desktop Dock FileTypes Font Keyboard InputAddons Locale Login Media Mouse
              Network NetworkNG Printers Screen Services UsersAndGroups)
  add_subdirectory(${prefs})
endforeach()
