# System tools, the login screen and the terminal
add_subdirectory(systools)        # init, ps, top, shutdown...
add_subdirectory(dlogin)          # the old boot's login window (bootmode=legacy)
add_subdirectory(loginwindow)     # the login screen loginserver runs
add_subdirectory(aterm)

# What start.sh and network-start.sh run
add_subdirectory(debug)           # dbterm
add_subdirectory(nettools)        # ifconfig, route, ping
add_subdirectory(dhcpc)
add_subdirectory(sb-agent)        # ./sb execute's end (debug images)

# Other applications
foreach(app slbmgr SimpleBurn aedit Albert archiver AttribEdit aview bzoom catalog charmap cpumon
            crypt DiskManager fsutils keymapconv Launch Man memmon mixer PrintQueue xpdf)
  add_subdirectory(${app})
endforeach()

add_subdirectory(Preferences)
