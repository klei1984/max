include(versions)
include(FetchContent)

if(EXISTS ${PROJECT_SOURCE_DIR}/dependencies/${FREETYPE_FILE})
	file(${FREETYPE_HASH_TYPE} ${PROJECT_SOURCE_DIR}/dependencies/${FREETYPE_FILE} FREETYPE_FILE_HASH)

	if(${FREETYPE_FILE_HASH} STREQUAL ${FREETYPE_HASH})
		set(FREETYPE_URI file://${PROJECT_SOURCE_DIR}/dependencies/${FREETYPE_FILE})
	endif()
endif()

FetchContent_Declare(
	FREETYPE
	TIMEOUT 120
	URL ${FREETYPE_URI}
	URL_HASH ${FREETYPE_HASH_TYPE}=${FREETYPE_HASH}
	DOWNLOAD_EXTRACT_TIMESTAMP FALSE
	OVERRIDE_FIND_PACKAGE
)

set(FT_DISABLE_BZIP2 ON)
set(FT_DISABLE_HARFBUZZ ON)
set(FT_DISABLE_PNG ON)
set(FT_DISABLE_BROTLI ON)
set(FT_DISABLE_HVF ON)
set(FT_DISABLE_ZLIB ON)
set(SKIP_INSTALL_ALL ON)

# Force Release build without debug info (treat as system library)
set(CMAKE_BUILD_TYPE_BACKUP ${CMAKE_BUILD_TYPE})
set(CMAKE_BUILD_TYPE Release)

FetchContent_MakeAvailable(FREETYPE)

# Restore build configuration
set(CMAKE_BUILD_TYPE ${CMAKE_BUILD_TYPE_BACKUP})

if(NOT TARGET Freetype::Freetype)
	add_library(Freetype::Freetype ALIAS freetype)
endif()
