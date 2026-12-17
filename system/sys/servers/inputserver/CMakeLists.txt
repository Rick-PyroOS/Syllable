add_subdirectory(libinputserver)
add_subdirectory(server)
add_subdirectory(devices)
add_subdirectory(filters)
add_subdirectory(tests)      # GlobalShortcutDemo (os::GlobalShortcuts)

# The add-on folders the server watches, on the image even when empty (no
# methods are built yet): it monitors all three at start-up.
install(DIRECTORY DESTINATION system/drivers/servers/inputserver/devices)
install(DIRECTORY DESTINATION system/drivers/servers/inputserver/filters)
install(DIRECTORY DESTINATION system/drivers/servers/inputserver/methods)
