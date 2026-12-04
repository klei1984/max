# Universal (arm64 and x86_64) macOS build with the Xcode toolchain.
#
# The oldest supported release is macOS 13.3 on both architectures. std::format reaches the floating point
# std::to_chars of the system libc++, which macOS ships from 13.3 on.

set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The /usr/bin drivers run the clang of the selected Xcode with the SDK of that Xcode.
set(CMAKE_C_COMPILER /usr/bin/clang)
set(CMAKE_CXX_COMPILER /usr/bin/clang++)

set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Architectures of the universal binary")
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "Oldest macOS release the game runs on")

# Same warning set as the other clang toolchains, every -Wno-* after -Wall. See toolchain-clang64-clang.cmake for why
# -Wshadow is absent.
add_compile_options(
	-Wall
	$<$<COMPILE_LANGUAGE:CXX>:-Wno-reorder-ctor>
	-Wno-switch
	-Wno-unused-function
	-Wno-unused-variable
	-Wignored-qualifiers
	-Wno-deprecated-declarations
)
