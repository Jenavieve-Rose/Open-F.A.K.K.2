# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - the game itself (phase 6): the engine built with its
# client, the SDL 3 platform layer and the renderer.
#
#   fakkcompatcl   engine/fakkcompat without DEDICATED, plus the cgame
#                  import table (fc_cgame.cpp)
#   fakkenginecl   the engine core (FAKK2_ENGINE_SOURCES) without DEDICATED,
#                  with engine/client in place of the null client
#   fakksdlcl      the SDL 3 platform layer without DEDICATED
#   openfakk2      the program: server, client and renderer in one process
#
# The headless targets (fakkengine, fakksdl, fakkded, fakkview) stay as they
# are: the same sources are compiled twice, once for each.

set(FAKK2_CLIENT_ENGINE_SOURCES ${FAKK2_ENGINE_SOURCES})
list(REMOVE_ITEM FAKK2_CLIENT_ENGINE_SOURCES engine/null/null_client.c)
file(GLOB FAKK2_CLIENT_SOURCES CONFIGURE_DEPENDS engine/client/*.c engine/client/*.cpp)

add_library(fakkcompatcl OBJECT
    engine/fakkcompat/fc_alias.c engine/fakkcompat/fc_tiki.cpp engine/fakkcompat/fc_game.cpp
    engine/fakkcompat/fc_commands.cpp engine/fakkcompat/fc_cgame.cpp
    engine/fakkcompat/fc_cgame_exercise.cpp)
target_include_directories(fakkcompatcl PRIVATE engine/qcommon engine/server engine/sys engine/fakkcompat
    engine/client engine/renderer)
target_compile_definitions(fakkcompatcl PRIVATE APP_MODULE)
target_link_libraries(fakkcompatcl PRIVATE fakkformats)
fakk2_strict_warnings(fakkcompatcl)

add_library(fakkenginecl STATIC ${FAKK2_CLIENT_ENGINE_SOURCES} ${FAKK2_CLIENT_SOURCES}
    $<TARGET_OBJECTS:fakkcompatcl>)
target_include_directories(fakkenginecl PUBLIC engine/qcommon engine/server engine/sys engine/fakkcompat
    engine/client)
target_compile_definitions(fakkenginecl PUBLIC APP_MODULE)
target_link_libraries(fakkenginecl PUBLIC fakkzlib fakkformats fakkrenderer SDL3::SDL3-static)
if(WIN32)
    target_compile_definitions(fakkenginecl PUBLIC _CRT_SECURE_NO_WARNINGS _WINSOCK_DEPRECATED_NO_WARNINGS)
    if(MINGW)
        target_compile_definitions(fakkenginecl PUBLIC __USE_MINGW_ANSI_STDIO=1)
    endif()
    target_link_libraries(fakkenginecl PUBLIC ws2_32 winmm psapi dbghelp)
elseif(APPLE)
    target_link_libraries(fakkenginecl PUBLIC "-framework Cocoa")
else()
    target_link_libraries(fakkenginecl PUBLIC ${CMAKE_DL_LIBS} m)
endif()
fakk2_engine_warnings(fakkenginecl)

add_library(fakksdlcl STATIC
    engine/sdl/sdl_window.c engine/sdl/sdl_input.c engine/sdl/sdl_mouse.c engine/sdl/sdl_snd.c)
target_include_directories(fakksdlcl PUBLIC engine/sdl engine/qcommon engine/server engine/sys)
target_compile_definitions(fakksdlcl PUBLIC APP_MODULE)
target_link_libraries(fakksdlcl PUBLIC SDL3::SDL3-static)
fakk2_engine_warnings(fakksdlcl)

add_executable(openfakk2 engine/sys/openfakk2_main.c)
if(APPLE OR MSVC)
    target_link_libraries(openfakk2 PRIVATE fakksdlcl fakkenginecl)
else()
    target_link_libraries(openfakk2 PRIVATE "$<LINK_GROUP:RESCAN,fakksdlcl,fakkenginecl>")
endif()
fakk2_engine_warnings(openfakk2)
if(APPLE)
    add_custom_command(TARGET openfakk2 POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${FAKK2_MSL_DIR}/fakk2.metallib" "$<TARGET_FILE_DIR:openfakk2>/fakk2.metallib"
        COMMENT "Copying fakk2.metallib beside openfakk2")
endif()
