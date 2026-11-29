# Skin in the Game: Underfoot, the ground plugin: an F4SE plugin for Fallout 4 next-gen (1.10.984).
# It is built on alandtse's fork of CommonLibF4, pinned as a submodule in extern/CommonLibF4.
cmake_minimum_required(VERSION 3.21)

# PLACEHOLDERS until he names them (the hub's entry 122): the plugin's file name, which is also
# the name the Script Extender shows, and its author line, which may stay empty.
set(PLUGIN_NAME "Underfoot")
set(PLUGIN_AUTHOR "")

project(
	SkinInTheGameUnderfoot
	VERSION 0.3.1
	LANGUAGES CXX
)

if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
	message(FATAL_ERROR "Build outside the source folder, for example: cmake --preset release")
endif()

# The library. The preset turns its old-gen and virtual-reality runtimes off, so it is built
# for next-gen alone.
add_subdirectory(extern/CommonLibF4/CommonLibF4 CommonLibF4)

configure_file(
	cmake/Plugin.h.in
	"${CMAKE_CURRENT_BINARY_DIR}/generated/Plugin.h"
	@ONLY
)

add_library(
	"${PROJECT_NAME}"
	SHARED
	src/main.cpp
	src/MaterialTable.h
	src/PCH.h
	"${CMAKE_CURRENT_BINARY_DIR}/generated/Plugin.h"
)

set_target_properties(
	"${PROJECT_NAME}"
	PROPERTIES
	OUTPUT_NAME "${PLUGIN_NAME}"
)

target_compile_features("${PROJECT_NAME}" PRIVATE cxx_std_23)

target_include_directories(
	"${PROJECT_NAME}"
	PRIVATE
	src
	"${CMAKE_CURRENT_BINARY_DIR}/generated"
)

target_link_libraries("${PROJECT_NAME}" PRIVATE CommonLibF4::CommonLibF4)

target_precompile_headers("${PROJECT_NAME}" PRIVATE src/PCH.h)

if(MSVC)
	target_compile_options("${PROJECT_NAME}" PRIVATE /utf-8)
	# A full symbol file beside the DLL, for crash logs, and no incremental linking in a release.
	target_link_options("${PROJECT_NAME}" PRIVATE /DEBUG:FULL /INCREMENTAL:NO /OPT:REF /OPT:ICF)
endif()
