# libatheos: shared library
# Converted from its Makefile (Neovim: Convert to CMakeLists.txt). Check it, then
# add_subdirectory() it from the CMakeLists.txt above if that doesn't yet.
# TODO(make): subdirectory <undef:SUBDIRS> (not found)
# TODO(make): set outside the Makefile, so left empty here: $(ATHEOS_SRC) $(DEPS)

set_source_files_properties(util/vstubs.S PROPERTIES LANGUAGE C COMPILE_OPTIONS "-x;assembler-with-cpp")
syllable_library(libatheos SONAME libatheos.so.3 SOURCES gui/rect.cpp gui/region.cpp
  gui/desktop.cpp gui/bitmap.cpp gui/view.cpp gui/tabview.cpp gui/window.cpp gui/slider.cpp
  gui/scrollbar.cpp gui/spinner.cpp gui/frameview.cpp gui/checkbox.cpp gui/textview.cpp
  gui/button.cpp gui/font.cpp gui/stdbitmaps.cpp gui/control.cpp gui/stringview.cpp gui/menu.cpp
  gui/tableview.cpp gui/sprite.cpp gui/progressbar.cpp gui/listview.cpp gui/directoryview.cpp
  gui/requesters.cpp gui/layoutview.cpp gui/radiobutton.cpp gui/filerequester.cpp
  gui/dropdownmenu.cpp gui/checkmenu.cpp gui/splitter.cpp gui/image.cpp gui/imageview.cpp
  gui/imagebutton.cpp gui/videooverlay.cpp util/appserverconfig.cpp util/looper.cpp
  util/handler.cpp util/application.cpp util/message.cpp util/messenger.cpp util/messagequeue.cpp
  util/invoker.cpp util/clipboard.cpp util/string.cpp util/regexp.cpp util/variant.cpp
  util/circularbuffer.cpp util/resources.cpp util/optionparser.cpp util/settings.cpp
  util/thread.cpp storage/filereference.cpp storage/fsnode.cpp storage/streamableio.cpp
  storage/seekableio.cpp storage/file.cpp storage/tempfile.cpp storage/directory.cpp
  storage/symlink.cpp storage/nodemonitor.cpp storage/path.cpp storage/memfile.cpp
  translation/translator.cpp util/vstubs.S OPTIONS -Wall -O2 LIBS m LINKS libatheos.so libatheos.so
  STRIP INSTALL system/libs)
