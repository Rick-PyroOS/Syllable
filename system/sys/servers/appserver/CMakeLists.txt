add_subdirectory(server)
add_subdirectory(drivers)

# The drivers and decorators are loaded into the appserver, so they're built
# against libos's headers as it is
syllable_libos_headers_in_dir(${CMAKE_CURRENT_SOURCE_DIR}/drivers)
