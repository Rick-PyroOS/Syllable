# libos: libsyllable with the cairo graphics stack (graphics::), the library
# the appserver moves to.  Its sources are libsyllable's plus graphics/, and
# its headers are its own: system/sys/include/os, libsyllable's
# (system/sys/include/syllable) plus the cairo work.

set(SOURCES
  gui/rect.cpp gui/region.cpp gui/desktop.cpp gui/bitmap.cpp gui/tabview.cpp
  gui/colors.cpp gui/view/view.cpp gui/view/view_geometry.cpp gui/view/view_paint.cpp
  gui/view/view_colors.cpp gui/view/view_style.cpp gui/vectorimage.cpp gui/view/view_text.cpp gui/view/view_tooltip.cpp gui/view/view_events.cpp gui/view/view_layout.cpp gui/layout.cpp
  gui/window/window.cpp gui/window/window_bars.cpp gui/action.cpp gui/actionlist.cpp gui/window/window_geometry.cpp gui/window/window_shape.cpp gui/window/window_render.cpp
  gui/slider.cpp gui/scrollbar.cpp gui/spinner.cpp gui/frameview.cpp
  gui/checkbox.cpp gui/button.cpp gui/font.cpp
  gui/control.cpp gui/stringview.cpp gui/tableview.cpp gui/tableview_v2.cpp
  gui/sprite.cpp gui/progressbar.cpp gui/busyindicator.cpp gui/requesters.cpp
  gui/layoutview.cpp gui/radiobutton.cpp gui/filerequester.cpp gui/dropdownmenu.cpp
  gui/splitter.cpp gui/image.cpp gui/imageview.cpp
  gui/dayview.cpp gui/directoryview.cpp
  gui/statusbar.cpp gui/toolbar.cpp gui/toolbarhost.cpp gui/stackview.cpp gui/stepindicator.cpp gui/wizard.cpp gui/separator.cpp gui/inputbox.cpp gui/tooltip.cpp gui/toast.cpp gui/osd.cpp gui/switch.cpp gui/themecursor.cpp gui/animate.cpp gui/statefader.cpp
  gui/chartview.cpp gui/gaugeview.cpp gui/timelineview.cpp
  gui/calendarview.cpp gui/dateview.cpp gui/timefield.cpp gui/splash.cpp
  gui/menu/menu.cpp gui/menu/checkmenu.cpp gui/menu/radiomenu.cpp gui/menu/popupmenu.cpp
  gui/colorselector/colorselector.cpp gui/colorselector/colorview.cpp
  gui/colorselector/colorwheel.cpp gui/colorselector/gradientview.cpp
  gui/fontrequester/fontrequester.cpp gui/fontrequester/fontrequesterview.cpp
  gui/colorrequester.cpp
  graphics/gfont.cpp graphics/transform.cpp graphics/colour.cpp graphics/penstyle.cpp
  graphics/fillstyle.cpp graphics/shape.cpp graphics/textlayout.cpp graphics/graphics_base.cpp
  graphics/graphics_view.cpp graphics/graphics_backend.cpp graphics/graphics_image.cpp
  graphics/graphics_ps.cpp graphics/pangosupport.cpp graphics/textmetrics.cpp
  graphics/controllook.cpp graphics/defaultcontrollook.cpp graphics/svgimage.cpp
  graphics/textengine.cpp graphics/textmarkdown.cpp graphics/texthighlight.cpp gui/itemmodel.cpp gui/itemlist.cpp gui/folderview.cpp gui/folderfileops.cpp
  gui/textfield.cpp gui/richtextcontrol.cpp gui/codeeditor.cpp
  # TODO: graphics/canvas.cpp
  util/appserverconfig.cpp util/looper.cpp util/handler.cpp util/application.cpp
  util/message.cpp util/messenger.cpp util/messagequeue.cpp util/invoker.cpp
  util/clipboard.cpp util/string.cpp util/regexp.cpp util/variant.cpp
  util/circularbuffer.cpp util/resources.cpp util/optionparser.cpp util/settings.cpp util/attributesettings.cpp util/settingscache.cpp util/json.cpp util/jsonpath.cpp util/jsonschema.cpp
  util/xml.cpp
  util/fuzzystring.cpp
  util/hash.cpp
  util/thread.cpp util/messagefilter.cpp util/event.cpp
  util/serviceinfo.cpp util/serverlink.cpp util/servicemanager.cpp util/serverdebug.cpp
  storage/filereference.cpp storage/filereference_info.cpp storage/filereference_rename.cpp
  storage/operation_copy.cpp storage/operation_move.cpp storage/operation_delete.cpp
  storage/fsnode.cpp storage/streamableio.cpp storage/seekableio.cpp storage/file.cpp
  storage/tempfile.cpp storage/directory.cpp storage/directory_create.cpp storage/symlink.cpp
  storage/nodemonitor.cpp storage/path.cpp storage/memfile.cpp storage/registrar.cpp
  storage/volumes.cpp util/datetime.cpp util/shortcutkey.cpp util/catalog.cpp util/keymap.cpp
  util/locale.cpp storage/attribute.cpp translation/translator.cpp util/random.cpp
  util/vstubs.S)

# os::animate is built on tweeny (thirdparty/tweeny, header-only, MIT),
# which needs C++17: that one file only, and no public header includes it
set_source_files_properties(gui/animate.cpp PROPERTIES
  COMPILE_OPTIONS "-std=gnu++17;-I${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/tweeny/include")

# preprocessed assembler, as makefile.rules builds .s files
set_source_files_properties(util/vstubs.S PROPERTIES LANGUAGE C COMPILE_OPTIONS "-x;assembler-with-cpp")

syllable_library(libos SONAME libos.so.1
  SOURCES ${SOURCES}
  OPTIONS -fexceptions -O2
  LIBS m syllable::cairo         # cairo, Pango, GLib, fontconfig, FreeType (cmake/ports/30-cairo.cmake)
       syllable::sqlite3         # SettingsCache (static SQLite, cmake/Ports.cmake)
       syllable::cjson           # os::JSON (static cJSON, cmake/Ports.cmake)
       syllable::libxml2         # os::XML (static libxml2 2.15, cmake/Ports.cmake)
       syllable::fzf             # os::FuzzyString (static fzf-native, cmake/Ports.cmake)
       libpthread libdl
  LINKS libos.so
  INSTALL system/libraries STRIP)
# libos's own headers (system/sys/include/os), for libos and, by the PUBLIC
# -I, first for everything that links it
syllable_libos_headers(libos)
target_include_directories(libos BEFORE PUBLIC ${SYLLABLE_OS_HEADERS})
# <servers/inputserver/...> headers (os::Application talks to the input server),
# <servers/libserver/protocol.h> (os::ServerLink and os::ServiceManager talk to
# init_server)
target_include_directories(libos PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)
# As libsyllable: the static ports' symbols stay inside libos
target_link_options(libos PRIVATE -Wl,--exclude-libs,libsqlite3.a:libcjson.a:libcjson_utils.a:libxml2.a:libfzf.a)
# libos's own calls and vtables bind to its own functions at link time, so the
# loader doesn't look each one up by name in every process (R_386_32 and
# JUMP_SLOT become R_386_RELATIVE).  Functions only: data, typeinfo and vtables
# stay global.  Nothing on the image overrides a libos function; libsyllable
# can't do the same yet (several programs carry their own os:: classes).
target_link_options(libos PRIVATE -Wl,-Bsymbolic-functions)
# catalogs/libsyllable.h for the sources; the catalogs themselves are the same
# as libsyllable's, which installs them (NAME libsyllable: libos loads them)
syllable_catalogs(libos NAME libsyllable DIR catalogs
  LANGS da de es fr hu nl pl pt-br ru sv)

add_subdirectory(tests)    # LibosTests: the same Google Test suite as LibsyllableTests, against libos

add_subdirectory(gallery)  # WidgetGallery, built on libos
add_subdirectory(tools/theme)
