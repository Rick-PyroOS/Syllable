# Colour themes: each one a JSON file of the system colour roles
# (os::default_color_t) for a light and, optionally, a dark mode, and the
# gradients decorators use.  The appserver loads
# /system/config/themes/<name>.json (its "theme" and "theme_mode" settings;
# servers/appserver/server/config.cpp).  A mode's optional "controls"
# object is read by libos's control look instead (DefaultControlLook):
# text field colours "warning", "error", "caret", "selection_inactive",
# "selection_inactive_text", and "caret_width" in points; the contrast
# ladder's button colours "button", "button_hover", "button_pressed",
# "button_border" and "highlight"; and the shading and motion numbers
# "gradient", "highlight_alpha", "inset_alpha", "focus_ring_width",
# "disabled_opacity" and "motion_scale" (0 turns the controls' animations
# off, 2 makes them twice as slow).  DefaultControlLook::
# GetThemeControlValue() says what each does.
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
#   close                         closable tabs
#   search, clear                 text fields: a search field's magnifier,
#                                 the button that clears a field
install(FILES
        Pyro/controls/arrow-up.svg Pyro/controls/arrow-down.svg
        Pyro/controls/arrow-left.svg Pyro/controls/arrow-right.svg
        Pyro/controls/chevron-up.svg Pyro/controls/chevron-down.svg
        Pyro/controls/chevron-left.svg Pyro/controls/chevron-right.svg
        Pyro/controls/check.svg Pyro/controls/check-partial.svg
        Pyro/controls/radio-dot.svg Pyro/controls/plus.svg
        Pyro/controls/minus.svg Pyro/controls/close.svg
        Pyro/controls/search.svg Pyro/controls/clear.svg
        DESTINATION system/config/themes/Pyro/controls)

# Icons by name (os::VectorImage::FromTheme( "document-save" ), Button::
# SetIcon( "edit-copy" )): /system/config/themes/<theme>/icons/<name>.svg,
# then Pyro's.  One-colour 16x16 SVGs that controls draw in their text
# colour; the names are the freedesktop icon naming spec's.
file(GLOB _pyro_icons RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/Pyro/icons/*.svg)
install(FILES ${_pyro_icons} DESTINATION system/config/themes/Pyro/icons)

# The cursors (black with a white outline; the appserver rasterises each once
# per theme, servers/appserver/server/cursors.cpp):
# /system/config/themes/<theme>/cursors/<name>.svg, and cursors.json beside
# them with the size to draw them at and each one's hotspot.  A theme without
# its own uses Pyro's; without either, the appserver's built-in bitmaps.
install(FILES
        Pyro/cursors/cursors.json
        Pyro/cursors/default.svg Pyro/cursors/text.svg Pyro/cursors/pointer.svg
        Pyro/cursors/wait.svg Pyro/cursors/move.svg Pyro/cursors/not-allowed.svg
        Pyro/cursors/crosshair.svg
        Pyro/cursors/resize-ew.svg Pyro/cursors/resize-ns.svg
        Pyro/cursors/resize-nwse.svg Pyro/cursors/resize-nesw.svg
        DESTINATION system/config/themes/Pyro/cursors)
