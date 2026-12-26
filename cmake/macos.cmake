# SPDX-License-Identifier: GPL-3.0-only
# macOS build, included from the top-level CMakeLists.txt.
#
# Only headers are needed. libobs and FFmpeg symbols are resolved at load time
# from the running OBS process, so the plugin never loads a second copy of them.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(NOT EXISTS "${OBS_SOURCE_DIR}/libobs/obs-module.h")
    message(FATAL_ERROR "Set OBS_SOURCE_DIR to the OBS 33.0.3 source tree.")
endif()
find_path(FFMPEG_INCLUDE_DIR NAMES libavcodec/avcodec.h
    HINTS /opt/homebrew/opt/ffmpeg/include
    DOC "FFmpeg headers with the same major version as the FFmpeg inside OBS.app")
find_path(SIMDE_INCLUDE_DIR NAMES simde/x86/sse2.h
    HINTS /opt/homebrew/opt/simde/include
    DOC "SIMDe headers, required by libobs on Apple Silicon")
if(NOT FFMPEG_INCLUDE_DIR OR NOT SIMDE_INCLUDE_DIR)
    message(FATAL_ERROR "FFmpeg or SIMDe headers not found. Run: brew install ffmpeg simde")
endif()
file(STRINGS "${FFMPEG_INCLUDE_DIR}/libavcodec/version_major.h" AVCODEC_MAJOR
    REGEX "define +LIBAVCODEC_VERSION_MAJOR +[0-9]+")
if(NOT AVCODEC_MAJOR MATCHES " 62$")
    message(FATAL_ERROR "OBS 33.0.3 uses FFmpeg 8, but the headers in ${FFMPEG_INCLUDE_DIR} "
        "are from another version. Set FFMPEG_INCLUDE_DIR to FFmpeg 8 headers.")
endif()

add_library(visor-obs MODULE
    src/plugin-main.cpp
    src/visor-source.cpp
)
target_include_directories(visor-obs PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_include_directories(visor-obs SYSTEM PRIVATE "${OBS_SOURCE_DIR}/libobs"
    "${FFMPEG_INCLUDE_DIR}" "${SIMDE_INCLUDE_DIR}")
target_link_libraries(visor-obs PRIVATE
    "-framework CoreFoundation" "-framework CoreGraphics" "-framework CoreText" objc)
target_link_options(visor-obs PRIVATE -Wl,-undefined,dynamic_lookup)
target_compile_definitions(visor-obs PRIVATE VISOR_OBS_VERSION="${PROJECT_VERSION}")
target_compile_options(visor-obs PRIVATE -Wall -Wextra -Wpedantic
    "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=." "-ffile-prefix-map=${OBS_SOURCE_DIR}=obs-studio")

set_target_properties(visor-obs PROPERTIES
    BUNDLE TRUE
    BUNDLE_EXTENSION "plugin"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in"
    PREFIX ""
    OUTPUT_NAME "visor-obs"
)
add_custom_command(TARGET visor-obs POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data/locale"
            "$<TARGET_BUNDLE_CONTENT_DIR:visor-obs>/Resources/locale"
    COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:visor-obs>"
    COMMENT "Adding locale files and ad-hoc signing visor-obs.plugin"
    VERBATIM
)

# USB network bridge for the goggles. libusb is linked statically so that the
# program also runs on a Mac without Homebrew.
find_path(LIBUSB_INCLUDE_DIR NAMES libusb.h PATH_SUFFIXES libusb-1.0
    HINTS /opt/homebrew/include)
find_library(LIBUSB_LIBRARY NAMES libusb-1.0.a HINTS /opt/homebrew/lib)
if(NOT LIBUSB_INCLUDE_DIR OR NOT LIBUSB_LIBRARY)
    message(FATAL_ERROR "libusb not found. Run: brew install libusb")
endif()
add_executable(visor-usb-bridge macos/visor-usb-bridge.c)
target_include_directories(visor-usb-bridge SYSTEM PRIVATE "${LIBUSB_INCLUDE_DIR}")
target_link_libraries(visor-usb-bridge PRIVATE "${LIBUSB_LIBRARY}"
    "-framework IOKit" "-framework CoreFoundation" "-framework Security")
target_compile_options(visor-usb-bridge PRIVATE -Wall -Wextra
    "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=.")
add_custom_command(TARGET visor-usb-bridge POST_BUILD
    COMMAND codesign --force --sign - "$<TARGET_FILE:visor-usb-bridge>"
    COMMENT "Ad-hoc signing visor-usb-bridge"
    VERBATIM
)

# The signed bundle is copied as is: install(TARGETS) could rewrite the binary
# and invalidate its signature.
install(DIRECTORY "$<TARGET_BUNDLE_DIR:visor-obs>" DESTINATION . USE_SOURCE_PERMISSIONS)
install(PROGRAMS "$<TARGET_FILE:visor-usb-bridge>" "macos/Goggles 3 USB bridge.command" DESTINATION .)
install(FILES INSTALL-macOS.md README.md LICENSE THIRD_PARTY_NOTICES.md DESTINATION .)
find_file(LIBUSB_LICENSE NAMES COPYING NO_DEFAULT_PATH REQUIRED
    HINTS "${LIBUSB_INCLUDE_DIR}/../../opt/libusb"
    DOC "libusb license text")
install(FILES "${LIBUSB_LICENSE}" DESTINATION . RENAME libusb-LICENSE.txt)
install(FILES CMakeLists.txt INSTALL-macOS.md README.md LICENSE THIRD_PARTY_NOTICES.md DESTINATION source)
install(DIRECTORY src data cmake macos DESTINATION source USE_SOURCE_PERMISSIONS)
install(FILES .internal/LICENSING.md DESTINATION source/.internal)

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_FILE_NAME "Visor-Native-Video-OBS-33.0.3-macos-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/dist")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
include(CPack)

add_custom_target(release_zip
    COMMAND "${CMAKE_CPACK_COMMAND}" --config "${CMAKE_CURRENT_BINARY_DIR}/CPackConfig.cmake"
    DEPENDS visor-obs visor-usb-bridge
    VERBATIM
)
