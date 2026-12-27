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

set(INSTALL_GTEST OFF)
set(BUILD_GMOCK OFF)

add_subdirectory("${RPK_GTEST_SOURCE_DIR}" googletest EXCLUDE_FROM_ALL)

add_executable(rpk_tests
	rpk_encoding_test.cpp
	rpk_extract_test.cpp
	rpk_icudata_test.cpp
	rpk_json_test.cpp
	rpk_lua_test.cpp
	rpk_meta_test.cpp
	rpk_pack_test.cpp
	rpk_res_test.cpp
	rpk_table_test.cpp
	rpk_test_files.cpp
	rpk_texts_test.cpp
	rpk_unpack_test.cpp
)

target_compile_options(rpk_tests PRIVATE -Wall -Wextra)
target_link_libraries(rpk_tests PRIVATE rpk_core gtest_main)
target_link_options(rpk_tests PRIVATE ${RPK_LINK_OPTIONS})
