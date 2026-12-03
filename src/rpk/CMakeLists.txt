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
set(RPK_GTEST_SOURCE_DIR "" CACHE PATH "GoogleTest source tree, the tests are built when set")

if(NOT IS_DIRECTORY "${RPK_LUA_SOURCE_DIR}" OR NOT IS_DIRECTORY "${RPK_JSON_SOURCE_DIR}")
	message(FATAL_ERROR "RPK_LUA_SOURCE_DIR and RPK_JSON_SOURCE_DIR must name source trees.")
endif()

set(BUILD_SHARED_LIBS OFF)
set(LUA_BUILD_STATIC ON)

add_subdirectory("${RPK_LUA_SOURCE_DIR}" lua EXCLUDE_FROM_ALL)

if(MINGW)
	set(RPK_LINK_OPTIONS -static)
endif()

add_library(rpk_core STATIC
	rpk_lua.cpp
	rpk_meta.cpp
	rpk_pack.cpp
	rpk_res.cpp
	rpk_table.cpp
)

target_include_directories(rpk_core PUBLIC
	"${CMAKE_CURRENT_SOURCE_DIR}"
	"${RPK_JSON_SOURCE_DIR}/include"
)

target_compile_definitions(rpk_core PUBLIC JSON_USE_IMPLICIT_CONVERSIONS=0 JSON_USE_GLOBAL_UDLS=0)
target_compile_options(rpk_core PRIVATE -Wall -Wextra)
target_link_libraries(rpk_core PUBLIC lua_static)

add_executable(rpk rpk.cpp)
target_compile_options(rpk PRIVATE -Wall -Wextra)
target_link_libraries(rpk PRIVATE rpk_core)
target_link_options(rpk PRIVATE ${RPK_LINK_OPTIONS})

if(RPK_GTEST_SOURCE_DIR)
	add_subdirectory(test)
endif()
