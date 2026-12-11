# libraries: folders
# Converted from its Makefile (Neovim: Convert to CMakeLists.txt). Check it, then
# add_subdirectory() it from the CMakeLists.txt above if that doesn't yet.
# TODO(make): set outside the Makefile, so left empty here: $(PYRO_SRC)

add_subdirectory(libos)
add_subdirectory(libsyllable)
add_subdirectory(libserver)
#add_subdirectory(libatheos)
