cmake_minimum_required(VERSION 3.30)
# OBS 33 runs on macOS 13 and newer. Ignored on Windows.
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Oldest supported macOS version")
project(visor-obs VERSION 0.1.0 LANGUAGES C CXX)

if(NOT WIN32 AND NOT APPLE)
    message(FATAL_ERROR "VISOR Native Video currently targets Windows and macOS.")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "VISOR Native Video currently targets 64-bit OBS Studio.")
endif()
if(WIN32 AND (CMAKE_GENERATOR_PLATFORM MATCHES "ARM64" OR CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64"))
    message(FATAL_ERROR "The Windows package layout targets x64, not ARM64.")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(OBS_SOURCE_DIR "" CACHE PATH "OBS 33.0.3 source tree")
set(OBS_IMPORT_LIBRARY "" CACHE FILEPATH "Import library for the official OBS 33.0.3 obs.dll")
set(OBS_DEPS_DIR "" CACHE PATH "OBS 2026-10-23 Windows x64 dependency bundle")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/obsconfig.h" "#pragma once\n#define OBS_RELEASE_CANDIDATE 0\n#define OBS_BETA 0\n")

if(APPLE)
    include(cmake/macos.cmake)
    return()
endif()

add_library(visor-obs MODULE
    src/plugin-main.cpp
    src/visor-source.cpp
)

target_include_directories(visor-obs PRIVATE "${OBS_SOURCE_DIR}/libobs"
    "${CMAKE_CURRENT_BINARY_DIR}" "${OBS_DEPS_DIR}/include")
target_link_libraries(visor-obs PRIVATE "${OBS_IMPORT_LIBRARY}"
    "${OBS_DEPS_DIR}/lib/avcodec.lib" "${OBS_DEPS_DIR}/lib/avutil.lib"
    "${OBS_DEPS_DIR}/lib/swscale.lib" ws2_32 gdiplus)
target_compile_definitions(visor-obs PRIVATE
    VISOR_OBS_VERSION="${PROJECT_VERSION}"
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

set_target_properties(visor-obs PROPERTIES
    PREFIX ""
    OUTPUT_NAME "visor-obs"
)

if(MSVC)
    target_compile_options(visor-obs PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(visor-obs PRIVATE -Wall -Wextra -Wpedantic)
endif()

# OBS 33+ Windows ProgramData plugin layout. The release packaging step will
# create the plugin root and include the matching locale/data files.
install(TARGETS visor-obs
    RUNTIME DESTINATION visor-obs
    LIBRARY DESTINATION visor-obs
)
install(DIRECTORY data/locale DESTINATION visor-obs/data)

install(FILES README.md LICENSE THIRD_PARTY_NOTICES.md DESTINATION .)
install(FILES "goggles 3 network setup.cmd" DESTINATION . OPTIONAL)
install(FILES CMakeLists.txt INSTALL-macOS.md README.md LICENSE THIRD_PARTY_NOTICES.md DESTINATION source)
install(DIRECTORY src data cmake macos DESTINATION source)
install(FILES .internal/LICENSING.md DESTINATION source/.internal)

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_FILE_NAME "Visor-Native-Video-OBS-33.0.3-win-x64")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/dist")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
include(CPack)

add_custom_target(release_zip ALL
    COMMAND "${CMAKE_CPACK_COMMAND}" --config "${CMAKE_CURRENT_BINARY_DIR}/CPackConfig.cmake" -C "$<CONFIG>"
    DEPENDS visor-obs
    VERBATIM
)
