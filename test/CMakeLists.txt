include(versions)
include(FetchContent)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/${GTEST_FILE})
	file(${GTEST_HASH_TYPE} ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/${GTEST_FILE} GTEST_FILE_HASH)

	if(${GTEST_FILE_HASH} STREQUAL ${GTEST_HASH})
		set(GTEST_URI file://${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/${GTEST_FILE})
	endif()
endif()

FetchContent_Declare(
	GTest
	QUIET
	TIMEOUT 60
	URL ${GTEST_URI}
	URL_HASH ${GTEST_HASH_TYPE}=${GTEST_HASH}
	DOWNLOAD_EXTRACT_TIMESTAMP FALSE
	OVERRIDE_FIND_PACKAGE
)

set(GTEST_FORCE_SHARED_CRT ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(GTest)

add_executable(
    max_tests
    test_main.cpp
    smartpointer.cpp
    smartlist.cpp
    smartarray.cpp
    sortedarray.cpp
    registerarray.cpp
    ../src/registerarray.cpp
    smartfile.cpp
    ../src/smartfile.cpp
    smartobjectarray.cpp
    utf8.cpp
    ../src/utf8.cpp
    textcase.cpp
    ../src/textcase.cpp
    textwrap.cpp
    ../src/textwrap.cpp
    text_buffers.cpp
    icu.cpp
    ../src/icu_data.cpp
    language.cpp
    ../src/language.cpp
    messages.cpp
    ../src/message.cpp
    ../src/message_formatter.cpp
    net_node.cpp
    net_packet.cpp
    ../src/net_packet.cpp
    pacing.cpp
    ../src/pacing.cpp
    worldfile.cpp
    ../src/worldfile.cpp
    ../src/rpk/rpk_json.cpp
    ../src/rpk/rpk_lua.cpp
    ../src/rpk/rpk_meta.cpp
    ../src/rpk/rpk_pack.cpp
    ../src/rpk/rpk_res.cpp
    ../src/rpk/rpk_texts.cpp
)

if(NOT BUILD_SHARED_LIBS)
	target_link_options(max_tests PRIVATE ${MAX_STATIC_LINK_OPTIONS})
	target_link_libraries(max_tests PRIVATE ${${PROJECT_NAME}_deps})
else()
	target_link_libraries(max_tests PRIVATE ${${PROJECT_NAME}_deps})
endif()

target_include_directories(max_tests PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/src
	${GAME_INCLUDES}
)

target_compile_definitions(max_tests PRIVATE MAX_TESTS_SOURCES="${CMAKE_SOURCE_DIR}/src")

target_link_libraries(max_tests PRIVATE gtest)

include(GoogleTest)

if(MINGW AND BUILD_SHARED_LIBS)
    add_custom_command(TARGET max_tests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_RUNTIME_DLLS:max_tests>" "$<TARGET_FILE_DIR:max_tests>"
        COMMAND_EXPAND_LISTS
    )
endif()

gtest_discover_tests(max_tests PROPERTIES
	LABELS "unit tests"
	DISCOVERY_TIMEOUT 240
)
