# libsyllable: Syllable's application framework (GUI, storage, messaging...)

set(SOURCES
  gui/rect.cpp gui/region.cpp gui/desktop.cpp gui/bitmap.cpp gui/view.cpp gui/tabview.cpp
  gui/window.cpp gui/slider.cpp gui/scrollbar.cpp gui/spinner.cpp gui/frameview.cpp
  gui/checkbox.cpp gui/textview.cpp gui/button.cpp gui/font.cpp gui/stdbitmaps.cpp
  gui/control.cpp gui/stringview.cpp gui/menu.cpp gui/tableview.cpp gui/tableview_v2.cpp
  gui/sprite.cpp gui/progressbar.cpp gui/listview.cpp gui/checkrow.cpp gui/requesters.cpp
  gui/layoutview.cpp gui/radiobutton.cpp gui/filerequester.cpp gui/dropdownmenu.cpp
  gui/checkmenu.cpp gui/splitter.cpp gui/image.cpp gui/imageview.cpp gui/imagebutton.cpp
  gui/treeview.cpp gui/checknode.cpp gui/popupmenu.cpp gui/iconview.cpp gui/icondirview.cpp
  gui/statusbar.cpp gui/toolbar.cpp gui/separator.cpp gui/inputbox.cpp gui/tooltip.cpp
  gui/calendarview.cpp gui/dateview.cpp gui/radiomenu.cpp gui/splash.cpp
  gui/colorselector/colorselector.cpp gui/colorselector/colorview.cpp
  gui/colorselector/colorwheel.cpp gui/colorselector/gradientview.cpp
  gui/fontrequester/fontrequester.cpp gui/fontrequester/fontrequesterview.cpp
  gui/colorrequester.cpp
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
  util/vstubs.s)

# preprocessed assembler, as makefile.rules builds .s files
set_source_files_properties(util/vstubs.s PROPERTIES LANGUAGE C COMPILE_OPTIONS "-x;assembler-with-cpp")

syllable_library(libsyllable SONAME libsyllable.so.8
  SOURCES ${SOURCES}
  OPTIONS -fexceptions -O2
  LIBS m syllable::sqlite3         # SettingsCache (static SQLite, cmake/Ports.cmake)
       syllable::cjson           # os::JSON (static cJSON, cmake/Ports.cmake)
       syllable::libxml2         # os::XML (static libxml2 2.15, cmake/Ports.cmake)
       syllable::fzf             # os::FuzzyString (static fzf-native, cmake/Ports.cmake)
  LINKS libsyllable.so             # -lsyllable for the native compilers (libos.so is libos's own now)
  INSTALL system/libraries STRIP)
# SQLite's, cJSON's, libxml2's and fzf-native's symbols stay inside
# libsyllable: a program with its own SQLite or libxml2 (Webster) or cJSON
# (-lcjson) gets its own, not libsyllable's
# <servers/inputserver/...> headers (os::Application talks to the input server),
# <servers/libserver/protocol.h> (os::ServerLink and os::ServiceManager talk to
# init_server)
target_include_directories(libsyllable PRIVATE ${SYLLABLE_SOURCE_DIR}/system/sys/include)
target_link_options(libsyllable PRIVATE -Wl,--exclude-libs,libsqlite3.a:libcjson.a:libcjson_utils.a:libxml2.a:libfzf.a)
syllable_catalogs(libsyllable NAME libsyllable DIR catalogs
  LANGS da de es fr hu nl pl pt-br ru sv
  INSTALL system/resources/catalogs)

add_subdirectory(gallery)  # WidgetGallery-libsyllable, built on libsyllable
add_subdirectory(tests)    # LibsyllableTests: os::JSON, os::XML, os::Map, os::HashMap, os::Stack, os::Queue, os::RingBuffer, os::Deque, os::PriorityQueue, os::Set, os::HashSet, os::LRUCache, the Concurrent queues and os::FuzzyString (Google Test)
