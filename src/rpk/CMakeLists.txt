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

# rpk is a build tool of the game. The game build configures this project for the build machine; it is never installed.

cmake_minimum_required(VERSION 3.28)

project(rpk LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(RPK_LUA_SOURCE_DIR "" CACHE PATH "Patched Lua source tree of the game")
set(RPK_JSON_SOURCE_DIR "" CACHE PATH "nlohmann json source tree")
set(RPK_LZ4_SOURCE_DIR "" CACHE PATH "LZ4 source tree")
set(RPK_JSONSCHEMA_SOURCE_DIR "" CACHE PATH "Patched JSON schema validator source tree of the game")
set(RPK_ICU_SOURCE_DIR "" CACHE PATH "Patched ICU source tree of the game")
set(RPK_GTEST_SOURCE_DIR "" CACHE PATH "GoogleTest source tree, the tests are built when set")

foreach(RPK_LIBRARY LUA JSON LZ4 JSONSCHEMA ICU)
	if(NOT IS_DIRECTORY "${RPK_${RPK_LIBRARY}_SOURCE_DIR}")
		message(FATAL_ERROR "RPK_${RPK_LIBRARY}_SOURCE_DIR must name a source tree.")
	endif()
endforeach()

# This build runs beside the jobs of the game build, which does not count its compilers.
set_property(GLOBAL PROPERTY JOB_POOLS rpk_compile=4)
set(CMAKE_JOB_POOL_COMPILE rpk_compile)

set(BUILD_SHARED_LIBS OFF)
set(LUA_BUILD_STATIC ON)

add_subdirectory("${RPK_LUA_SOURCE_DIR}" lua EXCLUDE_FROM_ALL)

# The static library only, as in the game. The command-line program is GPL-2.0 and never built.
set(LZ4_BUNDLED_MODE ON)
set(LZ4_BUILD_CLI OFF CACHE BOOL "Do not build lz4 CLI program")

add_subdirectory("${RPK_LZ4_SOURCE_DIR}/build/cmake" lz4 EXCLUDE_FROM_ALL)

# Normal forms have their data built in, so the common library alone is enough.
add_subdirectory("${RPK_ICU_SOURCE_DIR}" icu EXCLUDE_FROM_ALL)

add_library(rpk_jsonschema STATIC
	"${RPK_JSONSCHEMA_SOURCE_DIR}/src/json-patch.cpp"
	"${RPK_JSONSCHEMA_SOURCE_DIR}/src/json-schema-draft7.json.cpp"
	"${RPK_JSONSCHEMA_SOURCE_DIR}/src/json-uri.cpp"
	"${RPK_JSONSCHEMA_SOURCE_DIR}/src/json-validator.cpp"
)

target_include_directories(rpk_jsonschema SYSTEM PUBLIC
	"${RPK_JSONSCHEMA_SOURCE_DIR}/src"
	"${RPK_JSON_SOURCE_DIR}/include"
)

target_compile_definitions(rpk_jsonschema PUBLIC JSON_USE_IMPLICIT_CONVERSIONS=0 JSON_USE_GLOBAL_UDLS=0)

if(MINGW)
	set(RPK_LINK_OPTIONS -static)
endif()

add_library(rpk_core STATIC
	rpk_extract.cpp
	rpk_icudata.cpp
	rpk_json.cpp
	rpk_lua.cpp
	rpk_meta.cpp
	rpk_pack.cpp
	rpk_res.cpp
	rpk_table.cpp
	rpk_texts.cpp
)

target_include_directories(rpk_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rpk_core PRIVATE -Wall -Wextra)
target_link_libraries(rpk_core PUBLIC rpk_jsonschema lua_static lz4_static ICU::uc)

add_executable(rpk rpk.cpp)
target_compile_options(rpk PRIVATE -Wall -Wextra)
target_link_libraries(rpk PRIVATE rpk_core)
target_link_options(rpk PRIVATE ${RPK_LINK_OPTIONS})

if(RPK_GTEST_SOURCE_DIR)
	add_subdirectory(test)
endif()
