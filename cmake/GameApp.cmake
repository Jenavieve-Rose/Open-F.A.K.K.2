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
add_custom_target(openfakk2_app ALL
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${FAKK2_GAME_APP}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${FAKK2_GAME_APP}/Contents/MacOS" "${FAKK2_GAME_APP}/Contents/Resources"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_BINARY_DIR}/openfakk2-Info.plist" "${FAKK2_GAME_APP}/Contents/Info.plist"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_SOURCE_DIR}/app/icon/AppIcon.icns" "${FAKK2_MSL_DIR}/fakk2.metallib"
        "${FAKK2_GAME_APP}/Contents/Resources/"
    COMMAND "${CMAKE_COMMAND}" -E copy ${FAKK2_GAME_APP_CODE} "${FAKK2_GAME_APP}/Contents/MacOS/"
    COMMAND codesign --force --sign - "${FAKK2_GAME_APP}"
    DEPENDS ${FAKK2_GAME_APP_DEPS} fakkmsl
    COMMENT "Assembling openfakk2.app"
    VERBATIM)
