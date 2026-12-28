# Copyright (c) 2026 M.A.X. Port Team
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

# Builds rpk for the build machine, then the resource table, the fonts, the ICU data and PATCHES.RES.

include(ExternalProject)

find_package(FontForge REQUIRED)

if(CMAKE_HOST_WIN32)
	set(RPK_SUFFIX ".exe")
else()
	set(RPK_SUFFIX "")
endif()

set(RPK_BINARY_DIR "${CMAKE_BINARY_DIR}/rpk")
set(RPK_EXECUTABLE "${RPK_BINARY_DIR}/rpk${RPK_SUFFIX}")
set(RPK_META "${CMAKE_SOURCE_DIR}/src/assets/resources.json")
set(RPK_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
set(RPK_TABLE_HEADER "${RPK_GENERATED_DIR}/resourcetable.hpp")
set(RPK_TABLE_SOURCE "${RPK_GENERATED_DIR}/resourcetable.cpp")
set(RPK_ICU_KEEP_LIST "${CMAKE_SOURCE_DIR}/src/assets/icu_data.json")
set(RPK_ICU_DATA "${RPK_GENERATED_DIR}/icu_data.dat")
set(RPK_PATCHES "${CMAKE_BINARY_DIR}/PATCHES.RES")
set(RPK_FILE_LIST "${RPK_GENERATED_DIR}/json_files.txt")

set(RPK_CMAKE_ARGS
	-DCMAKE_BUILD_TYPE=Release
	-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
	-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
	-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
	-DRPK_LUA_SOURCE_DIR=${lua_SOURCE_DIR}
	-DRPK_JSON_SOURCE_DIR=${json_SOURCE_DIR}
	-DRPK_LZ4_SOURCE_DIR=${lz4_SOURCE_DIR}
	-DRPK_JSONSCHEMA_SOURCE_DIR=${jsonschema_SOURCE_DIR}
	-DRPK_ICU_SOURCE_DIR=${icu_SOURCE_DIR}
)

set(RPK_BYPRODUCTS "${RPK_EXECUTABLE}")

if(MAX_BUILD_TESTS)
	FetchContent_GetProperties(GTest SOURCE_DIR RPK_GTEST_SOURCE_DIR)

	set(RPK_TESTS_EXECUTABLE "${RPK_BINARY_DIR}/test/rpk_tests${RPK_SUFFIX}")

	list(APPEND RPK_CMAKE_ARGS -DRPK_GTEST_SOURCE_DIR=${RPK_GTEST_SOURCE_DIR})
	list(APPEND RPK_BYPRODUCTS "${RPK_TESTS_EXECUTABLE}")

	add_test(NAME rpk_tests COMMAND "${RPK_TESTS_EXECUTABLE}")
	set_tests_properties(rpk_tests PROPERTIES LABELS "unit tests")
endif()

ExternalProject_Add(rpk_tool
	SOURCE_DIR "${CMAKE_SOURCE_DIR}/src/rpk"
	BINARY_DIR "${RPK_BINARY_DIR}"
	CMAKE_ARGS ${RPK_CMAKE_ARGS}
	BUILD_ALWAYS TRUE
	BUILD_BYPRODUCTS ${RPK_BYPRODUCTS}
	INSTALL_COMMAND ""
)

add_custom_command(
	OUTPUT "${RPK_TABLE_HEADER}" "${RPK_TABLE_SOURCE}"
	COMMAND "${RPK_EXECUTABLE}" table "${RPK_META}" "${RPK_TABLE_HEADER}" "${RPK_TABLE_SOURCE}"
	DEPENDS rpk_tool "${RPK_EXECUTABLE}" "${RPK_META}"
	COMMENT "Generating the resource table"
	VERBATIM
)

target_sources(${PROJECT_NAME} PRIVATE "${RPK_TABLE_HEADER}" "${RPK_TABLE_SOURCE}")

add_custom_command(
	OUTPUT "${RPK_ICU_DATA}"
	COMMAND "${RPK_EXECUTABLE}" icudata "${ICU_DATA_PACKAGE}" "${RPK_ICU_KEEP_LIST}" "${RPK_ICU_DATA}"
	DEPENDS rpk_tool "${RPK_EXECUTABLE}" "${ICU_DATA_PACKAGE}" "${RPK_ICU_KEEP_LIST}"
	COMMENT "Generating the ICU data"
	VERBATIM
)

if(DEFINED ENV{SOURCE_DATE_EPOCH})
	set(RPK_SOURCE_DATE_EPOCH "$ENV{SOURCE_DATE_EPOCH}")
else()
	set(RPK_SOURCE_DATE_EPOCH 1762560000)
endif()

set(RPK_GENERATED_FILES "${RPK_ICU_DATA}")

foreach(RPK_FONT FONT1 FONT2 FONT5)
	set(RPK_FONT_SOURCE "${CMAKE_SOURCE_DIR}/src/assets/fonts/${RPK_FONT}.sfd")
	set(RPK_FONT_FILE "${RPK_GENERATED_DIR}/${RPK_FONT}.ttf")

	add_custom_command(
		OUTPUT "${RPK_FONT_FILE}"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${RPK_GENERATED_DIR}"
		COMMAND "${CMAKE_COMMAND}" -E env SOURCE_DATE_EPOCH=${RPK_SOURCE_DATE_EPOCH}
			"${FontForge_EXECUTABLE}" -quiet -lang=ff -c "Open($1); ScaleToEm(4096); Generate($2)"
			"${RPK_FONT_SOURCE}" "${RPK_FONT_FILE}"
		DEPENDS "${RPK_FONT_SOURCE}"
		COMMENT "Generating ${RPK_FONT}.ttf"
		VERBATIM
	)

	list(APPEND RPK_GENERATED_FILES "${RPK_FONT_FILE}")
endforeach()

# A new file changes the time of its folder, but on Windows Ninja may see the old time for long. The list of the files
# makes sure that a new file gets packed.
file(GLOB_RECURSE RPK_JSON_FILES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/assets/*.json")
list(JOIN RPK_JSON_FILES "\n" RPK_JSON_LIST)
file(CONFIGURE OUTPUT "${RPK_FILE_LIST}" CONTENT "${RPK_JSON_LIST}\n" @ONLY)

add_custom_command(
	OUTPUT "${RPK_PATCHES}"
	COMMAND "${RPK_EXECUTABLE}" pack "${RPK_META}" "${RPK_PATCHES}" --generated-dir "${RPK_GENERATED_DIR}"
		--depfile "${RPK_PATCHES}.d"
	DEPENDS rpk_tool "${RPK_EXECUTABLE}" "${RPK_META}" "${RPK_FILE_LIST}" ${RPK_GENERATED_FILES}
	DEPFILE "${RPK_PATCHES}.d"
	COMMENT "Packing PATCHES.RES"
	VERBATIM
)

add_custom_target(game_data ALL DEPENDS "${RPK_PATCHES}")
add_dependencies(${PROJECT_NAME} game_data)

# The tests read the text files of the source tree, and the fonts, the ICU data and PATCHES.RES of the build tree.
if(MAX_BUILD_TESTS)
	target_compile_definitions(max_tests PRIVATE
		MAX_TESTS_ASSETS="${CMAKE_SOURCE_DIR}/src/assets"
		MAX_TESTS_GENERATED="${RPK_GENERATED_DIR}"
		MAX_TESTS_ICU_DATA="${RPK_ICU_DATA}"
		MAX_TESTS_PATCHES="${RPK_PATCHES}"
	)

	add_dependencies(max_tests game_data)
endif()
