# Skin in the Game: Underfoot, the ground plugin: an F4SE plugin for Fallout 4 next-gen (1.10.984).
# It is built on alandtse's fork of CommonLibF4, pinned as a submodule in extern/CommonLibF4.
cmake_minimum_required(VERSION 3.21)

# Working names for now: the plugin's file name, which is also
# the name the Script Extender shows, and its author line, which may stay empty.
set(PLUGIN_NAME "Underfoot")
set(PLUGIN_AUTHOR "")

# What Windows shows on the DLL's Properties page (cmake/version.rc.in). There's no maker's name in it
# yet. At a release the comment changes, and the file flags go from 0x2L to 0x0L.
set(PLUGIN_PRODUCT "Skin in the Game")
set(PLUGIN_DESCRIPTION "Underfoot: the ground plugin for Skin in the Game, a Fallout 4 mod")
set(PLUGIN_COMMENTS "An F4SE plugin for Fallout 4. It runs only inside the game. Private test build.")
set(PLUGIN_LICENSE_LINE "Released under the GNU General Public License, version 3 or later.")
set(PLUGIN_FILE_FLAGS "0x2L")

# The commit it's built from, for the log's first line: a symbol file fits only the build it came
# from. GitHub's runners give it; any other build is a local one.
set(PLUGIN_COMMIT "$ENV{GITHUB_SHA}")
if(PLUGIN_COMMIT STREQUAL "")
	set(PLUGIN_COMMIT "no commit (a local build)")
endif()

project(
	SkinInTheGameUnderfoot
	VERSION 0.6.0
	LANGUAGES CXX
)

if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
	message(FATAL_ERROR "Build outside the source folder, for example: cmake --preset release")
endif()

# The library. The preset turns its old-gen and virtual-reality runtimes off, so it is built for
# next-gen alone.
add_subdirectory(extern/CommonLibF4/CommonLibF4 CommonLibF4)

set(GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(cmake/Plugin.h.in "${GENERATED}/Plugin.h" @ONLY)
configure_file(cmake/version.rc.in "${GENERATED}/version.rc" @ONLY)

add_library(
	"${PROJECT_NAME}"
	SHARED
	src/Feet.cpp
	src/Feet.h
	src/Globals.cpp
	src/Globals.h
	src/Ground.cpp
	src/Ground.h
	src/Guard.cpp
	src/Guard.h
	src/Kinds.cpp
	src/Kinds.h
	src/Lists.cpp
	src/Lists.h
	src/LogFile.cpp
	src/LogFile.h
	src/Marks.cpp
	src/Marks.h
	src/MaterialTable.h
	src/Materials.cpp
	src/Materials.h
	src/Memory.cpp
	src/Memory.h
	src/Order.cpp
	src/Order.h
	src/PCH.h
	src/Underfoot.cpp
	src/Underfoot.h
	src/Worn.cpp
	src/Worn.h
	src/main.cpp
	"${GENERATED}/Plugin.h"
	"${GENERATED}/version.rc"
)

set_target_properties("${PROJECT_NAME}" PROPERTIES OUTPUT_NAME "${PLUGIN_NAME}")
target_compile_features("${PROJECT_NAME}" PRIVATE cxx_std_23)
target_include_directories("${PROJECT_NAME}" PRIVATE src "${GENERATED}")
target_link_libraries("${PROJECT_NAME}" PRIVATE CommonLibF4::CommonLibF4)
target_precompile_headers("${PROJECT_NAME}" PRIVATE src/PCH.h)

# The offsets, checked against the library's own classes. It's compiled before the plugin is linked,
# and linked into nothing: src/Layout.cpp says why.
add_library(Layout OBJECT src/Layout.cpp src/Globals.h src/Guard.h src/Materials.h src/Order.h src/PCH.h src/Underfoot.h src/Worn.h)
target_compile_features(Layout PRIVATE cxx_std_23)
target_include_directories(Layout PRIVATE src)
target_link_libraries(Layout PRIVATE CommonLibF4::CommonLibF4)
add_dependencies("${PROJECT_NAME}" Layout)

if(MSVC)
	target_compile_options("${PROJECT_NAME}" PRIVATE /utf-8)
	target_compile_options(Layout PRIVATE /utf-8)
	# A full symbol file beside the DLL, for crash logs, and no incremental linking in a release. The
	# DLL names that file without the folder it was made in. And a map of what was linked: test/early.py
	# reads from it what runs as Windows loads the DLL.
	target_link_options("${PROJECT_NAME}" PRIVATE /DEBUG:FULL /INCREMENTAL:NO /OPT:REF /OPT:ICF /PDBALTPATH:%_PDB% "/MAP:$<TARGET_FILE_DIR:${PROJECT_NAME}>/${PLUGIN_NAME}.map")
endif()
