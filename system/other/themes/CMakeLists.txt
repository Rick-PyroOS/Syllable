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

# The control glyphs (one-colour SVGs the control look draws in the theme's
# colours, libos's DefaultControlLook::DrawThemeGlyph()):
# /system/config/themes/<theme>/controls/<glyph>.svg, a theme without its
# own using Pyro's.  16x16 with their own padding; the look scales them.
#   arrow-{up,down,left,right}    scroll bars, spinners, tab scrolling
#   chevron-{up,down,left,right}  dropdowns, submenus, tree nodes
#   check, check-partial          check boxes, checked menu items
#   radio-dot                     a selected radio button
#   plus, minus                   spinners
#   close                         closable tabs, clearing a field
install(FILES
        Pyro/controls/arrow-up.svg Pyro/controls/arrow-down.svg
        Pyro/controls/arrow-left.svg Pyro/controls/arrow-right.svg
        Pyro/controls/chevron-up.svg Pyro/controls/chevron-down.svg
        Pyro/controls/chevron-left.svg Pyro/controls/chevron-right.svg
        Pyro/controls/check.svg Pyro/controls/check-partial.svg
        Pyro/controls/radio-dot.svg Pyro/controls/plus.svg
        Pyro/controls/minus.svg Pyro/controls/close.svg
        DESTINATION system/config/themes/Pyro/controls)
