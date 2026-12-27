cmake_minimum_required (VERSION 3.28)

project(max LANGUAGES C CXX)

set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)

# Ensure BUILD_SHARED_LIBS defaults to OFF if not explicitly set
# Some dependencies (like Lua) set it to ON by default, which would override the preference
if(NOT DEFINED BUILD_SHARED_LIBS)
	set(BUILD_SHARED_LIBS OFF)
endif()

option(MAX_BUILD_TESTS "Build unit tests by default" ON)
option(MAX_ENABLE_UPNP "Use miniupnpc library" ON)

# The macOS linker leaves the debug info in the object files, only the dSYM sidecar carries it to the crash reporter.
if(WIN32 OR APPLE)
	set(MAX_SPLIT_DEBUG_SYMBOLS_DEFAULT ON)
else()
	set(MAX_SPLIT_DEBUG_SYMBOLS_DEFAULT OFF)
endif()

option(MAX_SPLIT_DEBUG_SYMBOLS
	"Split debug info into a sidecar, strip the executable and package the sidecar separately"
	${MAX_SPLIT_DEBUG_SYMBOLS_DEFAULT})

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

include(setup)

# Debug builds run long unattended AI games, -Og keeps them debuggable at a fraction of the -O0 cost. The debug-o2 presets
# are for long series of such games.
set(MAX_DEBUG_OPTIMIZATION "-Og" CACHE STRING "Optimization level of debug builds")
add_compile_options($<$<CONFIG:Debug>:${MAX_DEBUG_OPTIMIZATION}> $<$<CONFIG:Debug>:-ggdb>)

set(GAME_INCLUDES "")
set(GAME_SOURCES "")

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/src")

add_executable(${PROJECT_NAME} ${GAME_SOURCES})

set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "max-port")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/src/version_info.hpp.in" "${CMAKE_CURRENT_BINARY_DIR}/generated/version_info.hpp" @ONLY)

if(MINGW)
	# windres writes no dependency file, so the resource script's dependency on the version is set explicitly.
	set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/max.rc" PROPERTIES
		OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/version.hpp;${CMAKE_CURRENT_BINARY_DIR}/generated/version_info.hpp"
	)
endif()

# The threat model's kernels run for every danger query of the computer players, and the play tests run debug builds,
# so the file is optimized at least at -O2 in every configuration.
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/threatmodel.cpp" PROPERTIES
	COMPILE_OPTIONS "$<$<CONFIG:Debug,MinSizeRel>:-O2>"
)

target_include_directories(${PROJECT_NAME} PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/src
	${CMAKE_CURRENT_BINARY_DIR}/generated
	${GAME_INCLUDES}
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    SDL_ASSERT_LEVEL=2
)

if(MAX_ENABLE_UPNP)
	target_compile_definitions(${PROJECT_NAME} PUBLIC MAX_ENABLE_UPNP=1)
endif()

# macOS has no static system libraries, there only the project's own libraries are linked statically.
if(APPLE)
	set(MAX_STATIC_LINK_OPTIONS "")
else()
	set(MAX_STATIC_LINK_OPTIONS -static -static-libgcc -static-libstdc++)
endif()

if(NOT BUILD_SHARED_LIBS)
	set(${PROJECT_NAME}_deps SDL3::SDL3-static Miniaudio::Miniaudio Sha2::Sha2 nlohmann_json::nlohmann_json nlohmann_json_schema_validator::validator lua::static lz4::static ICU::i18n ICU::uc ICU::data Xoshiro::Xoshiro Enet::Enet Freetype::Freetype Libbacktrace::Libbacktrace)

	if(MAX_ENABLE_UPNP)
		list(APPEND ${PROJECT_NAME}_deps miniupnpc::miniupnpc)
	endif()

	target_link_options(${PROJECT_NAME} PUBLIC ${MAX_STATIC_LINK_OPTIONS})
	target_link_libraries(${PROJECT_NAME} PRIVATE ${${PROJECT_NAME}_deps})
else()
	set(${PROJECT_NAME}_deps SDL3::SDL3-shared Miniaudio::Miniaudio Sha2::Sha2 nlohmann_json::nlohmann_json nlohmann_json_schema_validator::validator lua::shared lz4::static ICU::i18n ICU::uc ICU::data Xoshiro::Xoshiro Enet::Enet Freetype::Freetype Libbacktrace::Libbacktrace)

	if(MAX_ENABLE_UPNP)
		list(APPEND ${PROJECT_NAME}_deps miniupnpc::miniupnpc)
	endif()

	target_link_libraries(${PROJECT_NAME} PRIVATE ${${PROJECT_NAME}_deps})
endif()

if(MINGW)
	target_link_options(${PROJECT_NAME} PRIVATE -mwindows)

	# Link a CodeView record to PE images when available for the crash report.
	include(CheckLinkerFlag)
	check_linker_flag(CXX "-Wl,--build-id" HAVE_LINKER_BUILD_ID)

	if(HAVE_LINKER_BUILD_ID)
		target_link_options(${PROJECT_NAME} PRIVATE -Wl,--build-id)
	endif()
endif()

include(sdl3)
include(libbacktrace)
include(freetype)
include(miniaudio)
include(sha2)
include(json)
include(jsonschema)
include(lua)
include(lz4)
include(icu)
include(xoshiro)

set(ENET_RELEASE ON)
include(enet)

if(MAX_ENABLE_UPNP)
	include(miniupnp)
endif()

if(MAX_SPLIT_DEBUG_SYMBOLS)
	if(APPLE)
		# strip voids the ad hoc signature of the linker, and arm64 Macs run signed code only.
		add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
			COMMAND dsymutil $<TARGET_FILE:${PROJECT_NAME}> -o $<TARGET_FILE:${PROJECT_NAME}>.dSYM
			COMMAND ${CMAKE_STRIP} -S $<TARGET_FILE:${PROJECT_NAME}>
			COMMAND codesign --force --sign - $<TARGET_FILE:${PROJECT_NAME}>
		)
	else()
		add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
			COMMAND ${CMAKE_OBJCOPY} ARGS --only-keep-debug	 $<TARGET_FILE:${PROJECT_NAME}> $<TARGET_FILE_BASE_NAME:${PROJECT_NAME}>.debug
			COMMAND ${CMAKE_STRIP} ARGS --strip-debug --strip-unneeded $<TARGET_FILE:${PROJECT_NAME}>
			COMMAND ${CMAKE_OBJCOPY} ARGS --add-gnu-debuglink $<TARGET_FILE_BASE_NAME:${PROJECT_NAME}>.debug $<TARGET_FILE:${PROJECT_NAME}>
		)
	endif()
endif()

if(MAX_BUILD_TESTS)
	enable_testing()
	add_subdirectory(test)
endif()

include(rpk)

set(CPACK_PACKAGE_VERSION_MAJOR ${GAME_VERSION_MAJOR})
set(CPACK_PACKAGE_VERSION_MINOR ${GAME_VERSION_MINOR})
set(CPACK_PACKAGE_VERSION_PATCH ${GAME_VERSION_PATCH})
set(CPACK_PACKAGE_VERSION ${CPACK_PACKAGE_VERSION_MAJOR}.${CPACK_PACKAGE_VERSION_MINOR}.${CPACK_PACKAGE_VERSION_PATCH})

set(CPACK_PACKAGE_NAME "max-port")
set(CPACK_PACKAGE_VENDOR "max-port")
set(CPACK_PACKAGE_CONTACT "M.A.X. Port Team")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/assets/LICENSE")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "M.A.X. Port v${GAME_VERSION_STRING}")
set(CPACK_PACKAGE_DESCRIPTION "M.A.X. Port is an SDL library based runtime executable for the 1996 MS-DOS\n" "game M.A.X.: Mechanized Assault & Exploration developed and published by\n" "Interplay Productions.")
set(CPACK_SOURCE_IGNORE_FILES "/\.git/;/\.github/;/\.settings/;/\.vscode/;\.gitignore;.\.launch;\.project;\.cproject;\.clang-format;\.gdbinit;README.md;/doc/;/build/;${CMAKE_BINARY_DIR};Debug;Release;RelWithDebInfo;MinSizeRel;/dependencies/.*\.tar\.gz;/dependencies/.*\.tgz")

if(APPLE)
	set(CPACK_SOURCE_GENERATOR "TGZ")

	# An app bundle on a disk image. SDL_GetBasePath() reports the Resources folder of a bundled executable, so the
	# game files go there.
	set(MAXPORT_BUNDLE_PATH "M.A.X. Port.app")
	set(GAME_INSTALL_PATH "${MAXPORT_BUNDLE_PATH}/Contents/Resources")

	set(CPACK_GENERATOR "DragNDrop")
	set(CPACK_SYSTEM_NAME "macOS-universal")
	set(CPACK_DMG_VOLUME_NAME "M.A.X. Port")
	set(CPACK_DMG_FORMAT "ULMO")

	set(MAXPORT_ICON_SOURCE "${CMAKE_SOURCE_DIR}/assets/max.png")
	set(MAXPORT_ICONSET "${CMAKE_BINARY_DIR}/max-port.iconset")
	set(MAXPORT_ICON "${CMAKE_BINARY_DIR}/max-port.icns")
	set(MAXPORT_ICON_COMMANDS)

	foreach(MAXPORT_ICON_SIZE 16 32 128)
		math(EXPR MAXPORT_ICON_SIZE_2X "${MAXPORT_ICON_SIZE} * 2")

		list(APPEND MAXPORT_ICON_COMMANDS
			COMMAND sips -z ${MAXPORT_ICON_SIZE} ${MAXPORT_ICON_SIZE} "${MAXPORT_ICON_SOURCE}"
				--out "${MAXPORT_ICONSET}/icon_${MAXPORT_ICON_SIZE}x${MAXPORT_ICON_SIZE}.png"
			COMMAND sips -z ${MAXPORT_ICON_SIZE_2X} ${MAXPORT_ICON_SIZE_2X} "${MAXPORT_ICON_SOURCE}"
				--out "${MAXPORT_ICONSET}/icon_${MAXPORT_ICON_SIZE}x${MAXPORT_ICON_SIZE}@2x.png"
		)
	endforeach()

	add_custom_command(
		OUTPUT "${MAXPORT_ICON}"
		COMMAND "${CMAKE_COMMAND}" -E rm -rf "${MAXPORT_ICONSET}"
		COMMAND "${CMAKE_COMMAND}" -E make_directory "${MAXPORT_ICONSET}"
		${MAXPORT_ICON_COMMANDS}
		COMMAND "${CMAKE_COMMAND}" -E copy "${MAXPORT_ICON_SOURCE}" "${MAXPORT_ICONSET}/icon_256x256.png"
		COMMAND iconutil --convert icns --output "${MAXPORT_ICON}" "${MAXPORT_ICONSET}"
		DEPENDS "${MAXPORT_ICON_SOURCE}"
		COMMENT "Generating max-port.icns"
		VERBATIM
	)

	add_custom_target(game_icon ALL DEPENDS "${MAXPORT_ICON}")

	configure_file("${CMAKE_SOURCE_DIR}/assets/Info.plist.in" "${CMAKE_BINARY_DIR}/Info.plist" @ONLY)

	install(TARGETS ${PROJECT_NAME}
		CONFIGURATIONS ${CMAKE_BUILD_TYPE}
		RUNTIME DESTINATION "${MAXPORT_BUNDLE_PATH}/Contents/MacOS"
	)

	install(FILES "${CMAKE_BINARY_DIR}/Info.plist" DESTINATION "${MAXPORT_BUNDLE_PATH}/Contents")
	install(FILES "${MAXPORT_ICON}" DESTINATION "${GAME_INSTALL_PATH}")

elseif(UNIX)
	set(CPACK_SOURCE_GENERATOR "TGZ")

	include(GNUInstallDirs)

	# The SteamOS package is one folder for a Steam depot: the game and its files at the top, the bundled libraries in
	# lib. It targets the Steam Linux Runtime 4.0 (steamrt4) and is built in its SDK.
	if(MAXPORT_STEAMOS_BUILD)
		set(GAME_INSTALL_PATH ".")
		set(GAME_INSTALL_LIB_PATH "lib")
		set(CPACK_GENERATOR "TGZ")
		set(CPACK_SYSTEM_NAME "SteamOS-x86_64")
	else()
		set(GAME_INSTALL_PATH "${CMAKE_INSTALL_DATADIR}/max-port")

		if(MAXPORT_FLATPAK_BUILD)
			set(GAME_INSTALL_LIB_PATH "${CMAKE_INSTALL_LIBDIR}")
		else()
			set(GAME_INSTALL_LIB_PATH "${CMAKE_INSTALL_LIBDIR}/max-port")
		endif()
	endif()

	set(DEP_BIN_DIRS)
	set(DEP_LIBRARY_REGEXES)

	foreach(TARGET_NAME ${${PROJECT_NAME}_deps})
		get_target_property(BIN_DIR ${TARGET_NAME} BINARY_DIR)
		list(APPEND DEP_BIN_DIRS "${BIN_DIR}")
		list(APPEND DEP_BIN_DIRS "${BIN_DIR}/lib")

		get_target_property(ALIASED_TARGET ${TARGET_NAME} ALIASED_TARGET)

		if(ALIASED_TARGET)
			set(DEP_TARGET ${ALIASED_TARGET})
		else()
			set(DEP_TARGET ${TARGET_NAME})
		endif()

		get_target_property(DEP_TARGET_TYPE ${DEP_TARGET} TYPE)

		if(DEP_TARGET_TYPE STREQUAL "SHARED_LIBRARY")
			list(APPEND DEP_LIBRARY_REGEXES
				"^$<TARGET_FILE_PREFIX:${DEP_TARGET}>$<TARGET_FILE_BASE_NAME:${DEP_TARGET}>.*$")
		endif()
	endforeach()

	if(DEP_LIBRARY_REGEXES)
		install(CODE "set(GAME_INSTALL_LIB_PATH \"${GAME_INSTALL_LIB_PATH}\")")
		install(CODE "set(DEP_BIN_DIRS \"${DEP_BIN_DIRS}\")")
		install(CODE "set(DEP_LIBRARY_REGEXES \"${DEP_LIBRARY_REGEXES}\")")
		install(CODE [[
		file(GET_RUNTIME_DEPENDENCIES
			EXECUTABLES $<TARGET_FILE:max>
			RESOLVED_DEPENDENCIES_VAR DEPS_RESOLVED
			UNRESOLVED_DEPENDENCIES_VAR DEPS_UNRESOLVED
			CONFLICTING_DEPENDENCIES_PREFIX DEPS_CONFLICTING
			DIRECTORIES ${DEP_BIN_DIRS}
			PRE_EXCLUDE_REGEXES
				 ".*"
			PRE_INCLUDE_REGEXES
				${DEP_LIBRARY_REGEXES}
		)

		if(DEPS_CONFLICTING_FILENAMES)
			message(WARNING "Conflicting dependencies for library: \"${DEPS_CONFLICTING}\"!")
		endif()

		foreach(DEP_REGEX ${DEP_LIBRARY_REGEXES})
			set(DEP_REGEX_MATCHED FALSE)

			foreach(DEP_FILE ${DEPS_RESOLVED})
				get_filename_component(DEP_FILE_NAME "${DEP_FILE}" NAME)

				if(DEP_FILE_NAME MATCHES "${DEP_REGEX}")
					set(DEP_REGEX_MATCHED TRUE)
					break()
				endif()
			endforeach()

			if(NOT DEP_REGEX_MATCHED)
				message(FATAL_ERROR "No shared dependency matches \"${DEP_REGEX}\", the package would "
					"be missing a library that the game needs at runtime.")
			endif()
		endforeach()

		foreach(DEP_FILE ${DEPS_RESOLVED})
			file(INSTALL
				FILES "${DEP_FILE}"
				FOLLOW_SYMLINK_CHAIN
				DESTINATION "${CMAKE_INSTALL_PREFIX}/${GAME_INSTALL_LIB_PATH}"
			)
		endforeach()
		]])
	endif()

	if(MAXPORT_STEAMOS_BUILD)
		set(MAXPORT_LAUNCHER_DIR ".")
		set(MAXPORT_INSTALL_RPATH "$ORIGIN/${GAME_INSTALL_LIB_PATH}")
	else()
		if(MAXPORT_FLATPAK_BUILD)
			set(MAXPORT_LAUNCHER_DIR "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}")
		elseif(MAXPORT_PKGMAKE_BUILD)
			set(MAXPORT_LAUNCHER_DIR "/usr/bin")
		else()
			set(MAXPORT_LAUNCHER_DIR "/usr/games")
		endif()

		set(MAXPORT_INSTALL_RPATH "$ORIGIN/../${GAME_INSTALL_LIB_PATH};$ORIGIN")
	endif()

	set_target_properties(${PROJECT_NAME} PROPERTIES INSTALL_RPATH "${MAXPORT_INSTALL_RPATH}")

	install(TARGETS ${PROJECT_NAME}
		CONFIGURATIONS ${CMAKE_BUILD_TYPE}
		RUNTIME DESTINATION "${MAXPORT_LAUNCHER_DIR}"
	)

	configure_file("${CMAKE_SOURCE_DIR}/assets/max-port.desktop.in" "${CMAKE_BINARY_DIR}/max-port.desktop" @ONLY)

	if(MAXPORT_FLATPAK_BUILD)
		configure_file("${CMAKE_SOURCE_DIR}/flatpak/metainfo.xml.in" "${CMAKE_BINARY_DIR}/metainfo.xml" @ONLY)
	elseif(NOT MAXPORT_STEAMOS_BUILD)
		install(FILES "${CMAKE_BINARY_DIR}/max-port.desktop"
			DESTINATION "${CMAKE_INSTALL_DATADIR}/applications"
		)

		install(FILES "${CMAKE_SOURCE_DIR}/assets/max.png"
			DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps"
			RENAME "max-port.png"
		)
	endif()
endif()

if(MINGW)
	set(CPACK_PACKAGE_INSTALL_DIRECTORY "M.A.X. Port")
	set(GAME_INSTALL_PATH ".")
	set(CPACK_GENERATOR "7Z")
	set(CPACK_SOURCE_GENERATOR "7Z")
	set(CPACK_PRE_BUILD_SCRIPTS "${CMAKE_SOURCE_DIR}/cmake/scripts/cpack_exclude_portable.cmake")

	include(nsis/nsis)

	install(TARGETS ${PROJECT_NAME}
		CONFIGURATIONS ${CMAKE_BUILD_TYPE}
		RUNTIME DESTINATION .
	)

	if(BUILD_SHARED_LIBS)
		set(DEP_BIN_DIRS)
		foreach(TARGET_NAME ${${PROJECT_NAME}_deps})
				get_target_property(BIN_DIR ${TARGET_NAME} BINARY_DIR)
				list(APPEND DEP_BIN_DIRS "${BIN_DIR}")
		endforeach()

		install(CODE "
			include(BundleUtilities)
			fixup_bundle(\"\${CMAKE_INSTALL_PREFIX}/$<TARGET_FILE_NAME:${PROJECT_NAME}>\" \"\" \"${DEP_BIN_DIRS}\")
			"
		)
	endif()
endif()

add_subdirectory(assets)

if(APPLE)
	# The bundle is signed as a whole once every file is in it. The ad hoc signature needs no developer account.
	install(CODE "
		execute_process(
			COMMAND codesign --force --sign - \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${MAXPORT_BUNDLE_PATH}\"
			COMMAND_ERROR_IS_FATAL ANY
		)
		"
	)
endif()

if(MAX_SPLIT_DEBUG_SYMBOLS)
	if(APPLE)
		set(CPACK_MAX_SYMBOLS_FILE "${CMAKE_BINARY_DIR}/max-port.dSYM")
	else()
		set(CPACK_MAX_SYMBOLS_FILE "${CMAKE_BINARY_DIR}/max-port.debug")
	endif()

	set(CPACK_MAX_SYMBOLS_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

	if(MINGW)
		set(CPACK_MAX_SYMBOLS_GENERATOR "7Z")
		set(CPACK_MAX_SYMBOLS_FORMAT "7zip")
		set(CPACK_MAX_SYMBOLS_TAR_FLAGS "cf")
		set(CPACK_MAX_SYMBOLS_SUFFIX "-symbols.7z")
	else()
		if(APPLE)
			set(CPACK_MAX_SYMBOLS_GENERATOR "DragNDrop")
		else()
			set(CPACK_MAX_SYMBOLS_GENERATOR "TGZ")
		endif()

		set(CPACK_MAX_SYMBOLS_FORMAT "gnutar")
		set(CPACK_MAX_SYMBOLS_TAR_FLAGS "czf")
		set(CPACK_MAX_SYMBOLS_SUFFIX "-symbols.tar.gz")
	endif()

	list(APPEND CPACK_POST_BUILD_SCRIPTS "${CMAKE_SOURCE_DIR}/cmake/scripts/cpack_symbols_package.cmake")
endif()

include(CPack)
