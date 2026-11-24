# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - the game modules (phase 3): Ritual's fgame and cgame as
# shared libraries (fgame.dylib / fgame.dll / fgame.so, and cgame).
#
# The source lists are the ones Ritual's fgame.dsp and cgame.dsp compiled;
# game/ also holds the files those projects left out (scripts/port/00-import.sh).
# FAKK2_BUILD_GAME stays OFF until the modules compile (chunk 3.3).

set(FAKK2_GAME_SHARED_SOURCES
    game/shared/bg_misc.c game/shared/bg_pmove.c game/shared/q_math.c game/shared/q_mathsys.c
    game/shared/q_shared.c game/shared/port_string.c game/shared/class.cpp game/shared/listener.cpp game/shared/str.cpp)
# win32/win_bounds.cpp, Ritual's debug bounds checker, is not built: DISABLE_BOUNDS
# was always defined and nothing called its two malloc wrappers (chunk 3.4).

set(FAKK2_FGAME_SOURCES
    PlayerStart actor ammo animate archive armor beam behavior bspline camera characterstate
    clusterbomb crossbow debuglines decals doors earthquake edenwater entity explosion
    flamethrower flashbang g_main g_phys g_spawn g_utils game gamecmds gamecvars gamescript gibs
    goo gravpath health hornofconjuring inventoryitem ipfilter item level light misc mover nature
    navigate object path player player_combat player_util portal powerups rope script scriptmaster
    scriptslave scriptvariable sentient shield soulsucker soundman spawners specialfx steering sword
    trigger vehicle viewthing weapon weaputils worldspawn)
list(TRANSFORM FAKK2_FGAME_SOURCES PREPEND game/fgame/)
list(TRANSFORM FAKK2_FGAME_SOURCES APPEND .cpp)

set(FAKK2_CGAME_SOURCES
    game/cgame/cg_beam.cpp game/cgame/cg_commands.cpp game/cgame/cg_consolecmds.c
    game/cgame/cg_drawtools.cpp game/cgame/cg_ents.c game/cgame/cg_lightstyles.cpp
    game/cgame/cg_main.c game/cgame/cg_marks.c game/cgame/cg_modelanim.c game/cgame/cg_player.cpp
    game/cgame/cg_playerstate.c game/cgame/cg_predict.c game/cgame/cg_servercmds.c
    game/cgame/cg_snapshot.c game/cgame/cg_sound.cpp game/cgame/cg_specialfx.cpp
    game/cgame/cg_swipe.cpp game/cgame/cg_testemitter.cpp game/cgame/cg_view.c
    game/cgame/script.cpp)

# Ritual shipped Release builds: NDEBUG was defined, so the asserts that
# retail maps trip (entity.cpp's world re-targeting, among others) were never
# compiled, and Class::operator new used gi.Malloc. The game code builds that
# way in every configuration; FAKK2_GAME_ASSERTS brings the asserts back for
# debugging (docs/DEVIATIONS.md).
option(FAKK2_GAME_ASSERTS "Compile Ritual's assert() calls into the game modules" OFF)

# Each module's code is an object library: the module links it, and so does
# fakkgametests (tests/game), which reaches Ritual's classes directly.
function(fakk2_game_module target define own_dir)
    add_library(${target}obj OBJECT ${ARGN})
    # The module's own folder first, so its headers win over shared/ ones.
    target_include_directories(${target}obj PUBLIC ${own_dir} game/shared)
    target_compile_definitions(${target}obj PUBLIC ${define})
    if(NOT FAKK2_GAME_ASSERTS)
        target_compile_definitions(${target}obj PUBLIC NDEBUG)
    endif()
    set_target_properties(${target}obj PROPERTIES
        C_VISIBILITY_PRESET hidden
        CXX_VISIBILITY_PRESET hidden            # only GetGameAPI / GetCGameAPI are exported (T3.1)
        VISIBILITY_INLINES_HIDDEN ON)
    fakk2_game_warnings(${target}obj)

    # Xcode does not link a target with no sources of its own, so each module
    # gets an empty one beside its object library's objects.
    set(stub "${CMAKE_BINARY_DIR}/module-${target}.cpp")   # C++, so Xcode links with clang++
    if(NOT EXISTS "${stub}")
        file(WRITE "${stub}" "/* ${target}: the code is in ${target}obj (cmake/Game.cmake). */\ntypedef int fakk2_module_${target};\n")
    endif()
    add_library(${target} MODULE "${stub}" $<TARGET_OBJECTS:${target}obj>)
    set_target_properties(${target} PROPERTIES
        PREFIX ""                               # fgame.dylib, not libfgame.dylib
        SUFFIX "${CMAKE_SHARED_LIBRARY_SUFFIX}" # .dylib on macOS, where MODULE defaults to .so
        LINKER_LANGUAGE CXX)
endfunction()

fakk2_game_module(fgame GAME_DLL game/fgame ${FAKK2_FGAME_SOURCES} ${FAKK2_GAME_SHARED_SOURCES})
fakk2_game_module(cgame CGAME_DLL game/cgame ${FAKK2_CGAME_SOURCES} ${FAKK2_GAME_SHARED_SOURCES})

if(NOT WIN32 AND NOT APPLE)
    # ELF: hidden visibility leaves libstdc++'s inline functions (std::sinf and
    # the like, declared with default visibility) exported; a version script
    # exports the entry point alone (T3.1).
    foreach(pair "fgame;GetGameAPI" "cgame;GetCGameAPI")
        list(GET pair 0 module)
        list(GET pair 1 entry)
        file(WRITE "${CMAKE_BINARY_DIR}/${module}.map" "{\n  global: ${entry};\n  local: *;\n};\n")
        target_link_options(${module} PRIVATE "-Wl,--version-script=${CMAKE_BINARY_DIR}/${module}.map")
    endforeach()
endif()

if(WIN32)
    # Ritual's export lists: a DLL exports what its .def file names (MSVC and
    # MinGW). Elsewhere PORT_EXPORT does it (game/shared/port_compat.h).
    target_sources(fgame PRIVATE game/fgame/game.def)
    target_sources(cgame PRIVATE game/cgame/cgame.def)
endif()

# fakkgametests (chunk 3.7, suite T3): Ritual's fgame code linked straight into
# a test program with the mock engine (tests/game) in place of the server.
if(FAKK2_BUILD_TESTS)
    file(GLOB FAKK2_GAME_TEST_SOURCES CONFIGURE_DEPENDS tests/game/*.cpp)
    add_executable(fakkgametests ${FAKK2_GAME_TEST_SOURCES}
        tests/unit/fakktest.cpp tests/unit/TestSupport.cpp tests/unit/runner_main.cpp
        $<TARGET_OBJECTS:fgameobj>)
    target_include_directories(fakkgametests PRIVATE tests/unit tests/game game/fgame game/shared)
    target_compile_definitions(fakkgametests PRIVATE GAME_DLL $<$<NOT:$<BOOL:${FAKK2_GAME_ASSERTS}>>:NDEBUG> "FAKK2_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\"")
    if(MINGW)
        target_compile_definitions(fakkgametests PRIVATE __USE_MINGW_ANSI_STDIO=1)
    endif()
    target_link_libraries(fakkgametests PRIVATE fakkformats)
    # The sources fgame compiles, so T3.2 can count their CLASS_DECLARATIONs.
    list(JOIN FAKK2_FGAME_SOURCES "\n" _fgame_list)
    list(JOIN FAKK2_GAME_SHARED_SOURCES "\n" _shared_list)
    file(WRITE "${CMAKE_BINARY_DIR}/fgame-sources.txt" "${_fgame_list}\n${_shared_list}\n")
    target_compile_definitions(fakkgametests PRIVATE "FAKK2_FGAME_SOURCES=\"${CMAKE_BINARY_DIR}/fgame-sources.txt\"")
    fakk2_game_warnings(fakkgametests)  # Ritual's headers need the game set
    add_test(NAME game COMMAND fakkgametests)
    set_tests_properties(game PROPERTIES TIMEOUT 1800)
endif()

# fakkcgametests (T3.11): cgame's code linked into a test program, for the
# checks that need its event table.
if(FAKK2_BUILD_TESTS)
    file(GLOB FAKK2_CGAME_TEST_SOURCES CONFIGURE_DEPENDS tests/cgame/*.cpp)
    add_executable(fakkcgametests ${FAKK2_CGAME_TEST_SOURCES}
        tests/unit/fakktest.cpp tests/unit/TestSupport.cpp tests/unit/runner_main.cpp
        $<TARGET_OBJECTS:cgameobj>)
    target_include_directories(fakkcgametests PRIVATE tests/unit game/cgame game/shared)
    target_compile_definitions(fakkcgametests PRIVATE CGAME_DLL $<$<NOT:$<BOOL:${FAKK2_GAME_ASSERTS}>>:NDEBUG>
        "FAKK2_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\"")
    if(MINGW)
        target_compile_definitions(fakkcgametests PRIVATE __USE_MINGW_ANSI_STDIO=1)
    endif()
    target_link_libraries(fakkcgametests PRIVATE fakkformats)
    fakk2_game_warnings(fakkcgametests)
    add_test(NAME cgame COMMAND fakkcgametests)
endif()

# fakkpmovereplay (T3.9): Ritual's Pmove on scripted commands, built twice,
# unoptimised and optimised, whatever the configuration; CTest requires the
# two to print the same final states. MSVC's Debug run-time checks cannot be
# combined with /O2, so there both copies use the configuration's flags and
# the Debug and Release CI jobs each run the comparison.
if(FAKK2_BUILD_TESTS)
    set(FAKK2_PMOVE_SOURCES tools/pmovereplay/main.c game/shared/bg_pmove.c game/shared/bg_misc.c
        game/shared/q_math.c game/shared/q_mathsys.c game/shared/q_shared.c game/shared/port_string.c)
    foreach(variant O0 O2)
        add_executable(fakkpmovereplay_${variant} ${FAKK2_PMOVE_SOURCES})
        target_include_directories(fakkpmovereplay_${variant} PRIVATE game/shared game/fgame)
        target_compile_definitions(fakkpmovereplay_${variant} PRIVATE GAME_DLL NDEBUG)
        fakk2_game_warnings(fakkpmovereplay_${variant})
        if(NOT MSVC)
            target_compile_options(fakkpmovereplay_${variant} PRIVATE -${variant})
            target_link_libraries(fakkpmovereplay_${variant} PRIVATE m)
        endif()
    endforeach()
    add_test(NAME pmove-determinism
             COMMAND ${CMAKE_COMMAND} -DDEBUG_EXE=$<TARGET_FILE:fakkpmovereplay_O0>
                     -DRELEASE_EXE=$<TARGET_FILE:fakkpmovereplay_O2> -P ${CMAKE_SOURCE_DIR}/cmake/compare-pmove.cmake)
endif()

# T3.1: each module exports exactly its entry point.
if(FAKK2_BUILD_TESTS)
    foreach(pair "fgame;GetGameAPI" "cgame;GetCGameAPI")
        list(GET pair 0 module)
        list(GET pair 1 entry)
        add_test(NAME ${module}-exports
                 COMMAND ${CMAKE_COMMAND} -DMODULE=$<TARGET_FILE:${module}> -DEXPECTED=${entry}
                         -DSYSTEM=${CMAKE_SYSTEM_NAME} -DNM=${CMAKE_NM} -DLINKER=${CMAKE_LINKER}
                         -DOBJDUMP=${CMAKE_OBJDUMP} -P ${CMAKE_SOURCE_DIR}/cmake/check-exports.cmake)
    endforeach()
endif()

# fakktests runs fakkded, which loads fgame from beside it (suite T4).
if(TARGET fakktests)
    add_dependencies(fakktests fgame)
endif()
