cmake_minimum_required(VERSION 3.21)

project(
	FollowerCombatRevo
	VERSION 0.1.0
	LANGUAGES CXX
)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/extern/CommonLibSSE-NG/CMakeLists.txt")
	message(FATAL_ERROR "CommonLibSSE-NG is missing. Run: git submodule update --init")
endif()

set(BUILD_TESTS OFF CACHE BOOL "Build the CommonLibSSE-NG tests." FORCE)
add_subdirectory(extern/CommonLibSSE-NG EXCLUDE_FROM_ALL)
include(extern/CommonLibSSE-NG/cmake/CommonLibSSE.cmake)

include(CheckIPOSupported)
check_ipo_supported(RESULT USE_IPO)
if(USE_IPO)
	set(CMAKE_INTERPROCEDURAL_OPTIMIZATION "$<$<CONFIG:RELEASE>:ON>")
endif()

add_commonlibsse_plugin(
	${PROJECT_NAME}
	NAME "Follower Combat Revo"
	AUTHOR "FollowerCombatRevo"
	VERSION ${PROJECT_VERSION}
	MINIMUM_SKSE_VERSION 2.2.6
	COMPATIBLE_RUNTIMES 1.6.1170.0
	SOURCES plugin/Plugin.cpp plugin/webbridge/WebWheel.cpp
)

target_precompile_headers(${PROJECT_NAME} PRIVATE plugin/PCH.h)

# dist/ mirrors the game's Data folder.
set(DIST_DIR "${CMAKE_BINARY_DIR}/dist")
set_target_properties(
	${PROJECT_NAME}
	PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY "${DIST_DIR}/SKSE/Plugins"
		RUNTIME_OUTPUT_DIRECTORY_RELEASE "${DIST_DIR}/SKSE/Plugins"
)

set(WHEEL_DIR Magelight/FollowerCombatRevo/views/wheel)
foreach(asset index.html wheel.css wheel.js "Sovngarde Light.ttf" OFL.txt)
	configure_file("${WHEEL_DIR}/${asset}" "${DIST_DIR}/${WHEEL_DIR}/${asset}" COPYONLY)
endforeach()
# dist/ may be linked into a mod manager, so keep an INI the user has edited.
if(NOT EXISTS "${DIST_DIR}/SKSE/Plugins/FollowerCombatRevo.ini")
	configure_file(config/FollowerCombatRevo.ini "${DIST_DIR}/SKSE/Plugins/FollowerCombatRevo.ini" COPYONLY)
endif()
