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
list(REMOVE_ITEM FAKK2_CLIENT_ENGINE_SOURCES engine/null/null_client.c engine/null/null_snddma.c)
file(GLOB FAKK2_CLIENT_SOURCES CONFIGURE_DEPENDS engine/client/*.c engine/client/*.cpp)
# the interface (chunk 6.4): openmohaa's uilib, its client half (cl_ui*.cpp,
# cl_inv*.cpp, usignal.cpp), and the part of its C++ core uilib stands on
# (Listener, Event, str, containers), without the script VM. Donor C++ kept
# close to openmohaa, so it takes the game modules' warning set: style
# diagnostics off, the 64-bit ones still errors.
file(GLOB FAKK2_UI_SOURCES CONFIGURE_DEPENDS engine/uilib/*.cpp engine/client/cl_ui*.cpp engine/client/cl_inv*.cpp
    engine/client/usignal.cpp)
list(REMOVE_ITEM FAKK2_CLIENT_SOURCES ${FAKK2_UI_SOURCES})
list(APPEND FAKK2_UI_SOURCES
    engine/corepp/class.cpp engine/corepp/con_set.cpp engine/corepp/con_timer.cpp engine/corepp/delegate.cpp
    engine/corepp/lightclass.cpp engine/corepp/listener.cpp engine/corepp/mem_blockalloc.cpp
    engine/corepp/mem_tempalloc.cpp engine/corepp/script.cpp engine/corepp/str.cpp
    engine/script/scriptexception.cpp engine/script/scriptvariable.cpp)
add_library(fakkuicl OBJECT ${FAKK2_UI_SOURCES})
target_include_directories(fakkuicl PRIVATE engine/qcommon engine/server engine/sys engine/fakkcompat
    engine/client engine/corepp engine/uilib engine/renderer)
target_compile_definitions(fakkuicl PRIVATE APP_MODULE)
target_link_libraries(fakkuicl PRIVATE fakkformats SDL3::SDL3-static)
fakk2_game_warnings(fakkuicl)
if(NOT MSVC)
    # printf-style wrappers that pass their format along (Class::error, str::printf)
    target_compile_options(fakkuicl PRIVATE -Wno-format-nonliteral)
endif()

add_library(fakkcompatcl OBJECT
    engine/fakkcompat/fc_alias.c engine/fakkcompat/fc_tiki.cpp engine/fakkcompat/fc_game.cpp
    engine/fakkcompat/fc_commands.cpp engine/fakkcompat/fc_cgame.cpp
    engine/fakkcompat/fc_cgame_exercise.cpp)
target_include_directories(fakkcompatcl PRIVATE engine/qcommon engine/server engine/sys engine/fakkcompat
    engine/client engine/renderer engine/sound)
target_compile_definitions(fakkcompatcl PRIVATE APP_MODULE)
target_link_libraries(fakkcompatcl PRIVATE fakkformats)
fakk2_strict_warnings(fakkcompatcl)

add_library(fakkenginecl STATIC ${FAKK2_CLIENT_ENGINE_SOURCES} ${FAKK2_CLIENT_SOURCES}
    $<TARGET_OBJECTS:fakkcompatcl>)
target_include_directories(fakkenginecl PRIVATE "${FAKK2_GENERATED_DIR}")
target_include_directories(fakkuicl PRIVATE "${FAKK2_GENERATED_DIR}")
add_dependencies(fakkenginecl fakkgitrev)
add_dependencies(fakkuicl fakkgitrev)
target_include_directories(fakkenginecl PUBLIC engine/qcommon engine/server engine/sys engine/fakkcompat
    engine/client engine/sound)
target_compile_definitions(fakkenginecl PUBLIC APP_MODULE)
target_link_libraries(fakkenginecl PUBLIC fakkzlib fakkformats fakkrenderer fakksound SDL3::SDL3-static)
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
    engine/sdl/sdl_window.c engine/sdl/sdl_input.c engine/sdl/sdl_mouse.c "${FAKK2_ICON_C}")
target_include_directories(fakksdlcl PUBLIC engine/sdl engine/qcommon engine/server engine/sys)
target_compile_definitions(fakksdlcl PUBLIC APP_MODULE)
target_link_libraries(fakksdlcl PUBLIC SDL3::SDL3-static)
fakk2_engine_warnings(fakksdlcl)

# The interface's objects go into the program itself, not the static
# library: uilib's widget classes register themselves (CLASS_DECLARATION)
# and nothing else names them, so a linker would leave them out of a library.
add_executable(openfakk2 engine/sys/openfakk2_main.c $<TARGET_OBJECTS:fakkuicl>)
# The engine libraries are C++, but openfakk2's own source is C. Link with the
# C++ driver; Xcode ignores LINKER_LANGUAGE and links a C target with clang, so
# it is also given libc++ by name.
set_target_properties(openfakk2 PROPERTIES LINKER_LANGUAGE CXX)
if(CMAKE_GENERATOR STREQUAL "Xcode")
    target_link_libraries(openfakk2 PRIVATE c++)
endif()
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
