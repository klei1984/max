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

# Builds rpk for the build machine, then the resource table, the fonts, PATCHES.RES and the data files next to the
# game executable.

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
set(RPK_FONT_DIR "${CMAKE_BINARY_DIR}/fonts")
set(RPK_TABLE_HEADER "${CMAKE_BINARY_DIR}/generated/resourcetable.hpp")
set(RPK_TABLE_SOURCE "${CMAKE_BINARY_DIR}/generated/resourcetable.cpp")
set(RPK_PATCHES "${CMAKE_BINARY_DIR}/PATCHES.RES")

set(RPK_CMAKE_ARGS
	-DCMAKE_BUILD_TYPE=Release
	-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
	-DRPK_LUA_SOURCE_DIR=${lua_SOURCE_DIR}
	-DRPK_JSON_SOURCE_DIR=${json_SOURCE_DIR}
)

set(RPK_BYPRODUCTS "${RPK_EXECUTABLE}")

# The toolchain files set CMAKE_SYSTEM_NAME, so CMake treats native builds as cross builds too.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL CMAKE_SYSTEM_NAME)
	list(APPEND RPK_CMAKE_ARGS -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER} -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER})
endif()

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

if(DEFINED ENV{SOURCE_DATE_EPOCH})
	set(RPK_SOURCE_DATE_EPOCH "$ENV{SOURCE_DATE_EPOCH}")
else()
	set(RPK_SOURCE_DATE_EPOCH 1762560000)
endif()

set(RPK_FONT_FILES)

foreach(RPK_FONT FONT1 FONT2 FONT5)
	set(RPK_FONT_SOURCE "${CMAKE_SOURCE_DIR}/src/assets/fonts/${RPK_FONT}.sfd")
	set(RPK_FONT_FILE "${RPK_FONT_DIR}/${RPK_FONT}.ttf")

	add_custom_command(
		OUTPUT "${RPK_FONT_FILE}"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${RPK_FONT_DIR}"
		COMMAND "${CMAKE_COMMAND}" -E env SOURCE_DATE_EPOCH=${RPK_SOURCE_DATE_EPOCH}
			"${FontForge_EXECUTABLE}" -quiet -lang=ff -c "Open($1); ScaleToEm(4096); Generate($2)"
			"${RPK_FONT_SOURCE}" "${RPK_FONT_FILE}"
		DEPENDS "${RPK_FONT_SOURCE}"
		COMMENT "Generating ${RPK_FONT}.ttf"
		VERBATIM
	)

	list(APPEND RPK_FONT_FILES "${RPK_FONT_FILE}")
endforeach()

add_custom_command(
	OUTPUT "${RPK_PATCHES}"
	COMMAND "${RPK_EXECUTABLE}" pack "${RPK_META}" "${RPK_PATCHES}" --generated-dir "${RPK_FONT_DIR}"
		--depfile "${RPK_PATCHES}.d"
	DEPENDS rpk_tool "${RPK_EXECUTABLE}" "${RPK_META}" ${RPK_FONT_FILES}
	DEPFILE "${RPK_PATCHES}.d"
	COMMENT "Packing PATCHES.RES"
	VERBATIM
)

set(RPK_DATA_FILES "${RPK_PATCHES}")

foreach(RPK_DATA help.json language.json maxint.json)
	add_custom_command(
		OUTPUT "${CMAKE_BINARY_DIR}/${RPK_DATA}"
		COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_SOURCE_DIR}/src/assets/scripts/${RPK_DATA}"
			"${CMAKE_BINARY_DIR}/${RPK_DATA}"
		DEPENDS "${CMAKE_SOURCE_DIR}/src/assets/scripts/${RPK_DATA}"
		VERBATIM
	)

	list(APPEND RPK_DATA_FILES "${CMAKE_BINARY_DIR}/${RPK_DATA}")
endforeach()

add_custom_target(game_data ALL DEPENDS ${RPK_DATA_FILES})
add_dependencies(${PROJECT_NAME} game_data)
