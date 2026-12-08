# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - the build (chunk 2.11).
#
#   cmake --preset <macos|windows-x64|windows-arm64|linux-x64|linux-arm64>
#   cmake --build --preset <preset>-debug   (or -release)
#   ctest --preset <preset>-debug
#
# Ninja on Windows and Linux, the Xcode generator on macOS (CMakePresets.json).
# Third-party code comes from the pinned copies under vendor/ (docs/UPSTREAM.md),
# never from system packages.
#
# Targets:
#   fakkformats     static library: bounds-checked file-format readers
#   fakkengine      static library: engine/qcommon, server, null, sys (headless)
#   fakkded         the headless engine
#   fakkassets      asset census and verifier
#   fakksdl         static library: the SDL 3 platform layer (window, input, audio device)
#   fakksdlsmoke    T2.16: opens a window, reports its size and scale, reads scripted input
#   fakktests       the unit tests (tests/unit), run by CTest on every system
#   fgame, cgame    the game modules (cmake/Game.cmake; FAKK2_BUILD_GAME)
#   Open-F.A.K.K.2, OpenFAKK2Tests, OpenFAKK2UITests   macOS only: the app shell and XCTest bundles
cmake_minimum_required(VERSION 3.24)

project(OpenFAKK2 VERSION 1.0.4 LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

option(FAKK2_BUILD_TESTS "Build fakktests and register it with CTest" ON)
option(FAKK2_BUILD_SDL "Build the SDL 3 platform layer and its smoke test" ON)
option(FAKK2_BUILD_GAME "Build the game modules fgame and cgame (phase 3)" ON)
option(FAKK2_BUILD_PHASE "macOS: build the PHASE sound back end (phase 7)" ON)
option(FAKK2_SANITIZE "Build everything with AddressSanitizer and UndefinedBehaviorSanitizer (clang, gcc)" OFF)
option(FAKK2_DSYM "macOS: compile with debug info and keep dSYMs beside openfakk2.app (chunk 9.5)" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.0" CACHE STRING "Minimum macOS version")
    # One Xcode scheme per target, so xcodebuild can build, run and test each.
    set(CMAKE_XCODE_GENERATE_SCHEME ON)
endif()

include(cmake/Warnings.cmake)

# Audit A9.4: generated/git_revision.h carries the build number and commit
# into q_version.h; fakkgitrev rewrites it on each build when they change.
set(FAKK2_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${FAKK2_GENERATED_DIR}")
add_custom_target(fakkgitrev
    COMMAND "${CMAKE_COMMAND}" "-DSRC=${CMAKE_SOURCE_DIR}" "-DOUT=${FAKK2_GENERATED_DIR}/git_revision.h"
        -P "${CMAKE_SOURCE_DIR}/cmake/GitRevision.cmake"
    BYPRODUCTS "${FAKK2_GENERATED_DIR}/git_revision.h"
    COMMENT "Checking the git revision"
    VERBATIM)

if(APPLE AND FAKK2_DSYM)
    # Debug info for the player's Release build, so crash reports can be
    # symbolicated (scripts/symbolicate.py); the optimisation stays.
    add_compile_options(-g)
endif()

if(FAKK2_SANITIZE AND NOT MSVC)
    # The command-line sanitizer build (scripts/run-tests.sh --sanitize runs
    # fakkgametests with it; the XCTest bundle uses Xcode's own switches).
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
    add_link_options(-fsanitize=address,undefined)
    # fakkded keeps fgame mapped between games (engine/sys/new/sys_main_new.c)
    add_compile_definitions(FAKK2_KEEP_GAME_LIBRARY)
endif()

# ---------------------------------------------------------------------------
# Vendored third-party code

# zlib 1.3.2 (vendor/zlib): pk3 reading in engine/formats and the engine's minizip.
add_library(fakkzlib STATIC
    vendor/zlib/adler32.c vendor/zlib/compress.c vendor/zlib/crc32.c vendor/zlib/deflate.c
    vendor/zlib/gzclose.c vendor/zlib/gzlib.c vendor/zlib/gzread.c vendor/zlib/gzwrite.c
    vendor/zlib/infback.c vendor/zlib/inffast.c vendor/zlib/inflate.c vendor/zlib/inftrees.c
    vendor/zlib/trees.c vendor/zlib/uncompr.c vendor/zlib/zutil.c)
target_include_directories(fakkzlib SYSTEM PUBLIC vendor/zlib)
if(NOT WIN32)
    target_compile_definitions(fakkzlib PRIVATE HAVE_UNISTD_H)
endif()
fakk2_third_party_warnings(fakkzlib)

# SDL 3.4.20 (vendor/sdl3), built from source as a static library.
if(FAKK2_BUILD_SDL)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
    set(SDL_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
    set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
    set(SDL_GPU OFF CACHE BOOL "" FORCE)
    set(SDL_RENDER OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
    set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
    add_subdirectory(vendor/sdl3 EXCLUDE_FROM_ALL SYSTEM)
    if(APPLE)
        # SDL's own build notes, not ours: its "-x objective-c" flag lands after
        # the input under Xcode, and its archive holds platform files with no
        # symbols on macOS.
        target_compile_options(SDL3-static PRIVATE -Wno-unused-command-line-argument)
        # the game is not sandboxed: SDL's keyboard grab may hold off the
        # system's shortcuts in full screen (sdl_input.c, in_grabkeyboard)
        target_compile_definitions(SDL3-static PRIVATE SDL_MAC_NO_SANDBOX=1)
        set_target_properties(SDL3-static PROPERTIES
            XCODE_ATTRIBUTE_OTHER_LIBTOOLFLAGS "-no_warning_for_no_symbols")
    endif()
endif()

# ---------------------------------------------------------------------------
# engine/formats

file(GLOB FAKK2_FORMATS_SOURCES CONFIGURE_DEPENDS engine/formats/src/*.cpp)
# minimp3 is third-party code built under its own warning settings, so it
# gets a target of its own (MSVC cannot lower one file's /W4 without a warning).
add_library(fakkminimp3 OBJECT engine/formats/src/minimp3_impl.c)
target_include_directories(fakkminimp3 SYSTEM PRIVATE vendor/minimp3)
fakk2_third_party_warnings(fakkminimp3)
add_library(fakkformats STATIC ${FAKK2_FORMATS_SOURCES} $<TARGET_OBJECTS:fakkminimp3>)
target_include_directories(fakkformats PUBLIC engine/formats/include)
target_include_directories(fakkformats SYSTEM PRIVATE vendor/minimp3)
target_link_libraries(fakkformats PUBLIC fakkzlib)
fakk2_strict_warnings(fakkformats)

# ---------------------------------------------------------------------------
# The engine core (openmohaa fork), headless

set(FAKK2_ENGINE_SOURCES
    engine/qcommon/cm_fencemask.c engine/qcommon/cm_load.c engine/qcommon/cm_patch.c
    engine/qcommon/cm_polylib.c engine/qcommon/cm_terrain.c engine/qcommon/cm_test.c engine/qcommon/cm_trace.c
    engine/qcommon/cm_trace_obfuscation.cpp engine/qcommon/cmd.c engine/qcommon/common.c engine/qcommon/crc.c
    engine/qcommon/cvar.c engine/qcommon/files.cpp engine/qcommon/huffman.cpp engine/qcommon/md4.c
    engine/qcommon/md5.c engine/qcommon/memory.c engine/qcommon/msg.cpp engine/qcommon/net_chan.c
    engine/qcommon/net_ip.c engine/qcommon/q_math.c engine/qcommon/q_shared.c
    engine/qcommon/unzip.c engine/qcommon/ioapi.c
    engine/server/sv_ccmds.c engine/server/sv_client.c engine/server/sv_game.c engine/server/sv_init.c
    engine/server/sv_main.c engine/server/sv_net_chan.c engine/server/sv_snapshot.c engine/server/sv_snd.c
    engine/server/sv_world.c engine/server/sv_level.c
    engine/null/null_client.c engine/null/null_snddma.c engine/null/null_tiki.c
    engine/sys/con_log.c engine/sys/sys_main.c engine/sys/new/sys_main_new.c)
if(WIN32)
    list(APPEND FAKK2_ENGINE_SOURCES engine/sys/con_win32.c engine/sys/sys_win32.c engine/sys/new/sys_win32_new.c)
else()
    list(APPEND FAKK2_ENGINE_SOURCES engine/sys/con_tty.c engine/sys/sys_unix.c engine/sys/new/sys_unix_new.c)
endif()
if(APPLE)
    list(APPEND FAKK2_ENGINE_SOURCES engine/sys/sys_osx.m)
    list(APPEND FAKK2_ENGINE_SOURCES engine/sys/sys_osx_gamedata.m engine/sys/sys_osx_log.c)
    set_source_files_properties(engine/sys/sys_osx_gamedata.m PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()

# engine/fakkcompat (phase 4): the FAKK2 game interface the server hands the
# game module. New code, so the strict warning set; it calls into the engine
# and the engine into it, so its objects go into the engine library.
add_library(fakkcompat OBJECT
    engine/fakkcompat/fc_alias.c engine/fakkcompat/fc_tiki.cpp engine/fakkcompat/fc_game.cpp
    engine/fakkcompat/fc_commands.cpp)
target_include_directories(fakkcompat PRIVATE engine/qcommon engine/server engine/sys engine/fakkcompat)
target_compile_definitions(fakkcompat PRIVATE DEDICATED APP_MODULE)
target_link_libraries(fakkcompat PRIVATE fakkformats)
if(WIN32)
    target_compile_definitions(fakkcompat PRIVATE _CRT_SECURE_NO_WARNINGS _WINSOCK_DEPRECATED_NO_WARNINGS)
    if(MINGW)
        target_compile_definitions(fakkcompat PRIVATE __USE_MINGW_ANSI_STDIO=1)
    endif()
endif()
fakk2_strict_warnings(fakkcompat)

add_library(fakkengine STATIC ${FAKK2_ENGINE_SOURCES} $<TARGET_OBJECTS:fakkcompat>)
target_include_directories(fakkengine PRIVATE "${FAKK2_GENERATED_DIR}")
add_dependencies(fakkengine fakkgitrev)
target_include_directories(fakkengine PUBLIC engine/qcommon engine/server engine/sys engine/fakkcompat)
target_compile_definitions(fakkengine PUBLIC DEDICATED APP_MODULE)
# engine/fakkcompat reads models, sounds and saves through engine/formats
target_link_libraries(fakkengine PUBLIC fakkzlib fakkformats)
if(WIN32)
    target_compile_definitions(fakkengine PUBLIC _CRT_SECURE_NO_WARNINGS _WINSOCK_DEPRECATED_NO_WARNINGS)
    if(MINGW)
        # C99 printf (%zu, %lld) instead of the Microsoft runtime's.
        target_compile_definitions(fakkengine PUBLIC __USE_MINGW_ANSI_STDIO=1)
    endif()
    target_link_libraries(fakkengine PUBLIC ws2_32 winmm psapi dbghelp)
elseif(APPLE)
    target_link_libraries(fakkengine PUBLIC "-framework Cocoa")
else()
    target_link_libraries(fakkengine PUBLIC ${CMAKE_DL_LIBS} m)
endif()
fakk2_engine_warnings(fakkengine)
# Third-party minizip, kept as upstream wrote it (K&R definitions).
fakk2_minizip_flags(engine/qcommon/unzip.c engine/qcommon/ioapi.c)

# Input for programs with no window: the SDL layer (fakksdl) replaces it.
add_library(fakknullinput STATIC engine/null/null_input.c)
fakk2_engine_warnings(fakknullinput)
target_include_directories(fakknullinput PRIVATE engine/qcommon)

# The engine calls IN_* and the input library calls back into the engine.
# Apple's and Microsoft's linkers search static libraries again as needed;
# GNU-style linkers read each once, so the pair goes in a group there.
function(fakk2_link_engine target input)
    if(APPLE OR MSVC)
        target_link_libraries(${target} PRIVATE ${input} fakkengine)
    else()
        target_link_libraries(${target} PRIVATE "$<LINK_GROUP:RESCAN,${input},fakkengine>")
    endif()
endfunction()

add_executable(fakkded engine/sys/fakkded_main.c)
fakk2_link_engine(fakkded fakknullinput)
fakk2_engine_warnings(fakkded)

# ---------------------------------------------------------------------------
# The sound system (phase 7): the core (channels, loops, music, sound0.txt)
# and its back ends, OpenAL Soft everywhere (loaded at run time from its
# headers in vendor/openal-soft) and PHASE on macOS. The client links it; so
# do the tests, which drive it through OpenAL Soft's loopback device.

set(FAKK2_SOUND_SOURCES engine/sound/snd_main.cpp engine/sound/snd_music.cpp engine/sound/snd_openal.cpp
    engine/sound/snd_geometry.cpp engine/sys/sys_openal.c)
if(APPLE AND FAKK2_BUILD_PHASE)
    list(APPEND FAKK2_SOUND_SOURCES engine/sound/snd_phase.m)
endif()
add_library(fakksound STATIC ${FAKK2_SOUND_SOURCES})
target_include_directories(fakksound PRIVATE engine/qcommon engine/server engine/sys)
target_include_directories(fakksound SYSTEM PRIVATE vendor/openal-soft/include)
# DEDICATED: sys_loadlib.h's loader is the system's (dlopen, LoadLibrary),
# not SDL's, so the headless tests link it without SDL
target_compile_definitions(fakksound PRIVATE DEDICATED APP_MODULE)
target_compile_features(fakksound PRIVATE cxx_std_17)
target_link_libraries(fakksound PUBLIC fakkformats)
if(APPLE AND FAKK2_BUILD_PHASE)
    target_compile_definitions(fakksound PRIVATE FAKK2_HAVE_PHASE)
    set_source_files_properties(engine/sound/snd_phase.m PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(fakksound PUBLIC "-framework PHASE" "-framework AVFAudio" "-framework ModelIO"
        "-framework Foundation")
endif()
if(NOT WIN32)
    target_link_libraries(fakksound PUBLIC ${CMAKE_DL_LIBS})
endif()
fakk2_strict_warnings(fakksound)

# ---------------------------------------------------------------------------
# Tools

add_executable(fakkassets tools/fakkassets/main.cpp)
target_link_libraries(fakkassets PRIVATE fakkformats)
fakk2_strict_warnings(fakkassets)

# ---------------------------------------------------------------------------
# The SDL 3 platform layer

# The window and Dock icon (app/icon/icon-256.bmp, made from icon-1024.png),
# embedded so every SDL window shows it on every platform without a file
# beside the program; SDL decodes BMP on its own.
set(FAKK2_ICON_BMP "${CMAKE_SOURCE_DIR}/app/icon/icon-256.bmp")
set(FAKK2_ICON_C "${CMAKE_BINARY_DIR}/generated/fakk2_icon.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FAKK2_ICON_BMP}")
file(READ "${FAKK2_ICON_BMP}" FAKK2_ICON_HEX HEX)
string(LENGTH "${FAKK2_ICON_HEX}" FAKK2_ICON_HEX_LENGTH)
math(EXPR FAKK2_ICON_SIZE "${FAKK2_ICON_HEX_LENGTH} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," FAKK2_ICON_BYTES "${FAKK2_ICON_HEX}")
file(WRITE "${FAKK2_ICON_C}.new"
    "/* SPDX-License-Identifier: GPL-2.0-or-later */\n"
    "/* Generated by CMakeLists.txt from app/icon/icon-256.bmp; do not edit. */\n"
    "#include <stddef.h>\n"
    "const unsigned char fakk2_icon_bmp[] = {${FAKK2_ICON_BYTES}};\n"
    "const size_t fakk2_icon_bmp_size = ${FAKK2_ICON_SIZE};\n")
file(COPY_FILE "${FAKK2_ICON_C}.new" "${FAKK2_ICON_C}" ONLY_IF_DIFFERENT)

if(FAKK2_BUILD_SDL)
    add_library(fakksdl STATIC
        engine/sdl/sdl_window.c engine/sdl/sdl_input.c engine/sdl/sdl_mouse.c "${FAKK2_ICON_C}")
    target_include_directories(fakksdl PUBLIC engine/sdl)
    target_include_directories(fakksdl PUBLIC engine/qcommon engine/server engine/sys)
    target_compile_definitions(fakksdl PUBLIC DEDICATED APP_MODULE)
    target_link_libraries(fakksdl PUBLIC SDL3::SDL3-static)
    fakk2_engine_warnings(fakksdl)

    add_executable(fakksdlsmoke tools/sdlsmoke/main.c tools/sdlsmoke/client_seam.c)
    fakk2_link_engine(fakksdlsmoke fakksdl)
    fakk2_engine_warnings(fakksdlsmoke)
endif()

# ---------------------------------------------------------------------------
# The renderer and fakkview (phase 5)

if(FAKK2_BUILD_SDL)
    include(cmake/Renderer.cmake)
    include(cmake/Client.cmake)
endif()

# ---------------------------------------------------------------------------
# Tests

if(FAKK2_BUILD_TESTS)
    enable_testing()
    file(GLOB FAKK2_TEST_SOURCES CONFIGURE_DEPENDS tests/unit/*.cpp)
    # The Vulkan probe (T0.11) is a macOS check of MoltenVK; it builds into the XCTest bundle.
    list(FILTER FAKK2_TEST_SOURCES EXCLUDE REGEX "VulkanProbeTests\\.cpp$")
    # the option-menu patch is plain C++ (AnimationTests)
    list(APPEND FAKK2_TEST_SOURCES engine/client/cl_uimenupatch.cpp)
    add_executable(fakktests ${FAKK2_TEST_SOURCES})
    target_compile_features(fakktests PRIVATE cxx_std_20)
    target_compile_definitions(fakktests PRIVATE "FAKK2_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\"")
    if(MINGW)
        target_compile_definitions(fakktests PRIVATE __USE_MINGW_ANSI_STDIO=1)
    endif()
    target_link_libraries(fakktests PRIVATE fakkformats fakksound)
    fakk2_link_engine(fakktests fakknullinput)
    add_dependencies(fakktests fakkded)
    fakk2_test_warnings(fakktests)
    # Suite T5 (RendererTests) opens windows and needs a GPU: CTest's
    # "renderer" test, where fakkview is built (cmake/Renderer.cmake)
    add_test(NAME unit COMMAND fakktests -RendererTests -ClientTests -SoundTests -CampaignTests)
    set_tests_properties(unit PROPERTIES TIMEOUT 1800)
    # Suite T8 (CampaignTests): every level's exit, 60 saves, and the six
    # language paks (which open a window); the soak only with FAKK2_RUN_SOAK=1
    add_test(NAME campaign COMMAND fakktests CampaignTests)
    set_tests_properties(campaign PROPERTIES TIMEOUT 14400 LABELS "window;gpu")
    # Suite T7 (SoundTests): OpenAL Soft's loopback device, and the default
    # output in real time for PHASE and device changes; skips what this
    # machine lacks (OpenAL Soft, an output device)
    add_test(NAME sound COMMAND fakktests SoundTests)
    set_tests_properties(sound PROPERTIES TIMEOUT 3600 LABELS "audio")
    if(TARGET fakkview)
        add_dependencies(fakktests fakkview)
        add_test(NAME renderer COMMAND fakktests RendererTests)
        set_tests_properties(renderer PROPERTIES TIMEOUT 14400 LABELS "window;gpu")
    endif()
    # Suite T6 (ClientTests) runs the game itself, with a window
    if(TARGET openfakk2)
        add_dependencies(fakktests openfakk2)
        add_test(NAME client COMMAND fakktests ClientTests)
        set_tests_properties(client PROPERTIES TIMEOUT 3600 LABELS "window;gpu")
    endif()
    # T2.16, headless part: fakkded boots to its console and quits. A
    # synthetic data folder (one default.cfg, no retail bytes) stands in for
    # the game data, so the test runs on every CI machine.
    set(FAKK2_SMOKE_DATA "${CMAKE_BINARY_DIR}/smoke-data")
    file(WRITE "${FAKK2_SMOKE_DATA}/fakk/default.cfg" "// Open-F.A.K.K.2 boot smoke test\nset smoke_ok 1\n")
    add_test(NAME fakkded-boot
             COMMAND fakkded +set dedicated 1 +set fs_basepath "${FAKK2_SMOKE_DATA}"
                     +set fs_homepath "${FAKK2_SMOKE_DATA}/home" +quit)
    set_tests_properties(fakkded-boot PROPERTIES
        PASS_REGULAR_EXPRESSION "Common Initialization Complete"
        FAIL_REGULAR_EXPRESSION "Couldn't load default.cfg;ERROR")
    if(FAKK2_BUILD_SDL)
        add_test(NAME sdl-smoke COMMAND fakksdlsmoke)
    endif()
endif()

# ---------------------------------------------------------------------------
# The game modules (Ritual's fgame and cgame)

if(FAKK2_BUILD_GAME)
    include(cmake/Game.cmake)
endif()
if(APPLE AND TARGET openfakk2)
    include(cmake/GameApp.cmake)
endif()

# ---------------------------------------------------------------------------
# macOS: the app shell and the XCTest bundles (Xcode generator)

if(APPLE AND CMAKE_GENERATOR STREQUAL "Xcode")
    include(cmake/MacApp.cmake)
endif()
