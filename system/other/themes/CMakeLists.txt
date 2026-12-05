# Colour themes: each one a JSON file of the system colour roles
# (os::default_color_t) for a light and, optionally, a dark mode, and the
# gradients decorators use.  The appserver loads
# /system/config/themes/<name>.json (its "theme" and "theme_mode" settings;
# servers/appserver/server/config.cpp).
install(FILES Pyro.json Syllable.json DESTINATION system/config/themes)

# The Pyro window decorator's button glyphs (one-colour SVGs it fills with
# the theme's colours): /system/config/themes/<theme>/buttons/<button>.svg,
# a theme without its own using Pyro's
install(FILES Pyro/buttons/close.svg Pyro/buttons/zoom.svg Pyro/buttons/minimize.svg
        DESTINATION system/config/themes/Pyro/buttons)
