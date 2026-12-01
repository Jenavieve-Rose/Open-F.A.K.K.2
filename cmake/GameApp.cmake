# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - openfakk2.app: the game program as an app, so macOS knows
# it for a game (Game Mode in full screen; a bare program is never
# considered). It holds copies of the program and the game modules, and the
# shaders in Resources; the bare openfakk2 beside it stays for the tests.
# Included after cmake/Game.cmake, so the modules' targets exist.

set(FAKK2_GAME_APP "${CMAKE_BINARY_DIR}/openfakk2.app")
configure_file("${CMAKE_SOURCE_DIR}/app/macos/openfakk2-Info.plist.in" "${CMAKE_BINARY_DIR}/openfakk2-Info.plist" @ONLY)
set(FAKK2_GAME_APP_CODE "$<TARGET_FILE:openfakk2>")
set(FAKK2_GAME_APP_DEPS openfakk2)
foreach(module fgame cgame)
    if(TARGET ${module})
        list(APPEND FAKK2_GAME_APP_CODE "$<TARGET_FILE:${module}>")
        list(APPEND FAKK2_GAME_APP_DEPS ${module})
    endif()
endforeach()
# Chunk 9.3: the libraries the program loads at run time (the Vulkan loader,
# MoltenVK, OpenAL Soft) are copied from Homebrew into Contents/Frameworks,
# with their licence texts; one missing leaves the app on Homebrew's copy.
set(FAKK2_HOMEBREW_PREFIXES /opt/homebrew /usr/local)
find_file(FAKK2_BUNDLE_VULKAN libvulkan.1.dylib PATHS ${FAKK2_HOMEBREW_PREFIXES} PATH_SUFFIXES opt/vulkan-loader/lib NO_DEFAULT_PATH)
find_file(FAKK2_BUNDLE_MOLTENVK libMoltenVK.dylib PATHS ${FAKK2_HOMEBREW_PREFIXES} PATH_SUFFIXES opt/molten-vk/lib NO_DEFAULT_PATH)
find_file(FAKK2_BUNDLE_OPENAL libopenal.1.dylib PATHS ${FAKK2_HOMEBREW_PREFIXES} PATH_SUFFIXES opt/openal-soft/lib NO_DEFAULT_PATH)
set(FAKK2_BUNDLE_LIBS "")
set(FAKK2_BUNDLE_MVK "")
set(FAKK2_BUNDLE_LICENSES
    "COPYING.txt=${CMAKE_SOURCE_DIR}/COPYING"
    "Ritual.md=${CMAKE_SOURCE_DIR}/game/LICENSE-ritual.md"
    "SDL3.txt=${CMAKE_SOURCE_DIR}/vendor/sdl3/LICENSE.txt"
    "zlib.txt=${CMAKE_SOURCE_DIR}/vendor/zlib/LICENSE"
    "minimp3.txt=${CMAKE_SOURCE_DIR}/vendor/minimp3/LICENSE")
if(FAKK2_BUNDLE_VULKAN AND FAKK2_BUNDLE_MOLTENVK)
    list(APPEND FAKK2_BUNDLE_LIBS "${FAKK2_BUNDLE_VULKAN}" "${FAKK2_BUNDLE_MOLTENVK}")
    set(FAKK2_BUNDLE_MVK "${FAKK2_BUNDLE_MOLTENVK}")
    get_filename_component(dir "${FAKK2_BUNDLE_VULKAN}" DIRECTORY)
    list(APPEND FAKK2_BUNDLE_LICENSES "Vulkan-Loader.txt=${dir}/../LICENSE.txt")
    get_filename_component(dir "${FAKK2_BUNDLE_MOLTENVK}" DIRECTORY)
    list(APPEND FAKK2_BUNDLE_LICENSES "MoltenVK.txt=${dir}/../LICENSE")
else()
    message(WARNING "openfakk2.app: Homebrew's vulkan-loader or molten-vk not found; the app will not carry Vulkan")
endif()
if(FAKK2_BUNDLE_OPENAL)
    list(APPEND FAKK2_BUNDLE_LIBS "${FAKK2_BUNDLE_OPENAL}")
    get_filename_component(dir "${FAKK2_BUNDLE_OPENAL}" DIRECTORY)
    list(APPEND FAKK2_BUNDLE_LICENSES "OpenAL-Soft.txt=${dir}/../COPYING")
else()
    message(WARNING "openfakk2.app: Homebrew's openal-soft not found; the app will not carry OpenAL Soft")
endif()
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/openfakk2-bundle.cmake" CONTENT
"set(APP \"${FAKK2_GAME_APP}\")
set(LIBS \"${FAKK2_BUNDLE_LIBS}\")
set(MOLTENVK \"${FAKK2_BUNDLE_MVK}\")
set(LICENSES \"${FAKK2_BUNDLE_LICENSES}\")
set(GIT_REVISION_HEADER \"${FAKK2_GENERATED_DIR}/git_revision.h\")
")

# Chunk 9.5: with FAKK2_DSYM, dsymutil writes each program's dSYM to
# dSYMs/ beside the app before the copies are signed; build-app.sh archives
# them by version and commit for scripts/symbolicate.py.
set(FAKK2_GAME_APP_DSYM_COMMANDS "")
if(FAKK2_DSYM)
    foreach(code IN LISTS FAKK2_GAME_APP_CODE)
        list(APPEND FAKK2_GAME_APP_DSYM_COMMANDS
            COMMAND dsymutil "${code}" -o "${CMAKE_BINARY_DIR}/dSYMs/$<PATH:GET_FILENAME,${code}>.dSYM")
    endforeach()
endif()

add_custom_target(openfakk2_app ALL
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${FAKK2_GAME_APP}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${FAKK2_GAME_APP}/Contents/MacOS" "${FAKK2_GAME_APP}/Contents/Resources"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_BINARY_DIR}/openfakk2-Info.plist" "${FAKK2_GAME_APP}/Contents/Info.plist"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_SOURCE_DIR}/app/icon/AppIcon.icns" "${FAKK2_MSL_DIR}/fakk2.metallib"
        "${FAKK2_GAME_APP}/Contents/Resources/"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${CMAKE_BINARY_DIR}/dSYMs"
    ${FAKK2_GAME_APP_DSYM_COMMANDS}
    COMMAND "${CMAKE_COMMAND}" -E copy ${FAKK2_GAME_APP_CODE} "${FAKK2_GAME_APP}/Contents/MacOS/"
    COMMAND "${CMAKE_COMMAND}" "-DCONFIG=${CMAKE_BINARY_DIR}/openfakk2-bundle.cmake"
        -P "${CMAKE_SOURCE_DIR}/cmake/BundleLibs.cmake"
    DEPENDS ${FAKK2_GAME_APP_DEPS} fakkmsl
    COMMENT "Assembling openfakk2.app"
    VERBATIM)
