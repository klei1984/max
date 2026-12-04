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

# Finds the FontForge command line program, which compiles the game fonts.
#
# Result variables:
# FontForge_FOUND - True if fontforge was found.
# FontForge_EXECUTABLE - Path to the fontforge executable.
# FontForge_VERSION - Version from fontforge --version.

# MSYS2 has no i686 package and the toolchains find their compiler by MSYS2 prefix, so every MSYS2 prefix is a hint.
if(CMAKE_HOST_WIN32)
	if(DEFINED ENV{MSYS2_ROOT})
		file(TO_CMAKE_PATH "$ENV{MSYS2_ROOT}" _fontforge_msys2_root)
	else()
		set(_fontforge_msys2_root "c:/msys64")
	endif()

	set(_fontforge_hints
		"${_fontforge_msys2_root}/ucrt64/bin"
		"${_fontforge_msys2_root}/mingw64/bin"
		"${_fontforge_msys2_root}/clang64/bin"
	)
elseif(CMAKE_HOST_APPLE)
	# The FontForge app of the project's releases keeps the command line program in its bundle. The app is built for
	# x86_64, so Apple silicon Macs run it through Rosetta.
	set(_fontforge_hints
		"/Applications/FontForge.app/Contents/Resources/opt/local/bin"
		"$ENV{HOME}/Applications/FontForge.app/Contents/Resources/opt/local/bin"
	)
endif()

find_program(FontForge_EXECUTABLE
	NAMES fontforge
	HINTS ${_fontforge_hints}
	DOC "FontForge command line program"
)

if(FontForge_EXECUTABLE)
	execute_process(
		COMMAND "${FontForge_EXECUTABLE}" --version
		OUTPUT_VARIABLE _fontforge_version_output
		ERROR_VARIABLE _fontforge_version_output
		OUTPUT_STRIP_TRAILING_WHITESPACE
		ERROR_STRIP_TRAILING_WHITESPACE
	)

	if(_fontforge_version_output MATCHES "fontforge ([0-9]+)")
		set(FontForge_VERSION "${CMAKE_MATCH_1}")
	endif()
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(FontForge
	REQUIRED_VARS FontForge_EXECUTABLE
	VERSION_VAR FontForge_VERSION
)

mark_as_advanced(FontForge_EXECUTABLE)
