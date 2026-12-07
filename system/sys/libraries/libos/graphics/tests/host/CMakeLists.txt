# graphics::TextEngine on the host (Linux or macOS with Pango, cairo and
# Google Test installed), outside the Syllable build: it uses only the C++
# library, Pango and cairo.  From this directory,
#
#   cmake -B build && cmake --build build -j
#   build/TextEngineTests
#   build/TextEngineBench 100000
#
# Built with -DTEXTENGINE_HOST: Pango's default font map, no libos lock.
cmake_minimum_required(VERSION 3.13)
project(textengine_host CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
option(TEXTENGINE_ASAN "Build with AddressSanitizer and UBSan" OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(PANGO REQUIRED IMPORTED_TARGET pangocairo)
find_package(GTest REQUIRED)

set(_root ${CMAKE_CURRENT_SOURCE_DIR}/../../../../..)
add_library(textengine STATIC ${_root}/libraries/libos/graphics/textengine.cpp ${_root}/libraries/libos/graphics/textmarkdown.cpp ${_root}/libraries/libos/graphics/texthighlight.cpp)
target_include_directories(textengine PUBLIC ${_root}/include/os)
target_compile_definitions(textengine PUBLIC TEXTENGINE_HOST)
target_compile_options(textengine PRIVATE -Wall)
target_link_libraries(textengine PUBLIC PkgConfig::PANGO)
if(TEXTENGINE_ASAN)
  target_compile_options(textengine PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(textengine PUBLIC -fsanitize=address,undefined)
endif()

add_executable(TextEngineTests textengine_test.cpp textengine_rich_test.cpp textmarkdown_test.cpp texthighlight_test.cpp)
target_link_libraries(TextEngineTests textengine GTest::gtest_main)

add_executable(TextEngineBench textengine_bench.cpp)
target_link_libraries(TextEngineBench textengine)
