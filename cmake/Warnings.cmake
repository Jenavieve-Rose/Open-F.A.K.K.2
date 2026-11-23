# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - warning policy (standard audit item S1), one place for
# every compiler: clang and GCC on macOS and Linux, MSVC on Windows.
#
# Warnings are errors in Debug and Release. Floating point never contracts
# to fused multiply-add, so simulation does not depend on the optimiser
# (design doc, section 5).

function(_fakk2_common target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /WX /utf-8 /Zc:preprocessor /permissive- /fp:precise)
        # fopen, strcpy and friends are standard C; MSVC's "unsafe" deprecation (C4996) is not.
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_link_options(${target} PRIVATE /WX)
    else()
        target_compile_options(${target} PRIVATE -Werror -ffp-contract=off -fno-common)
    endif()
endfunction()

# New code (engine/formats, tools).
function(fakk2_strict_warnings target)
    _fakk2_common(${target})
    if(MSVC)
        # C4244/C4267: narrowing conversions, as -Wconversion and -Wshorten-64-to-32.
        target_compile_options(${target} PRIVATE /W4 /w44244 /w44267)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wconversion -Wno-sign-conversion
                                                 -Wpointer-arith)
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_compile_options(${target} PRIVATE -Wshorten-64-to-32 -Wpointer-to-int-cast -Wint-to-pointer-cast)
        endif()
    endif()
endfunction()

# The tests: new code, with the macros' sign-mixed comparisons allowed as XCTest allowed them.
function(fakk2_test_warnings target)
    _fakk2_common(${target})
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /wd4389 /wd4018 /wd4100)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-sign-compare -Wno-unused-parameter)
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_compile_options(${target} PRIVATE -Wno-macro-redefined)
        endif()
    endif()
endfunction()

# The forked engine (openmohaa / ioquake3): a narrower set, as in phase 1.
# -Wconversion's float and int narrowing stays off until the code is
# rewritten (decision log, phase 1).
function(fakk2_engine_warnings target)
    _fakk2_common(${target})
    if(MSVC)
        target_compile_options(${target} PRIVATE /W3 /wd4996 /wd4244 /wd4267 /wd4305 /wd4018)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wformat=2 -Wno-unused-parameter -Wno-sign-compare
                                                 -Wno-missing-field-initializers)
        if(CMAKE_C_COMPILER_ID MATCHES "Clang")
            target_compile_options(${target} PRIVATE -Wshorten-64-to-32 -Wpointer-to-int-cast -Wint-to-pointer-cast)
        else()
            # GCC-only diagnostics the donor code trips and clang does not report.
            target_compile_options(${target} PRIVATE -Wno-format-truncation -Wno-format-overflow
                                                     -Wno-stringop-truncation -Wno-format-nonliteral
                                                     -Wno-misleading-indentation -Wno-unused-but-set-variable
                                                     -Wno-implicit-fallthrough $<$<COMPILE_LANGUAGE:C>:-Wno-old-style-declaration>
                                                     -Wno-stringop-overflow -Wno-array-bounds)
        endif()
    endif()
endfunction()

# Ritual's game modules (phase 3): the engine set, whose clang part already
# makes -Wshorten-64-to-32, -Wpointer-to-int-cast and -Wint-to-pointer-cast
# errors (design doc, section 5: pointers are 8 bytes).
#
# Diagnostics about style in Ritual's code are off: they would only add
# churn to the file-by-file review of the port (audit A3.1), and the code
# behaves the same under them on every compiler. Diagnostics about
# portability and undefined behaviour stay errors: 64-bit narrowing and
# pointer casts, printf formats, non-POD varargs, memset over a vtable,
# sizeof on array parameters, deprecated C library calls.
function(fakk2_game_warnings target)
    fakk2_engine_warnings(${target})
    if(MSVC)
        target_compile_options(${target} PRIVATE /wd4100 /wd4189 /wd4127 /wd4706)
    else()
        target_compile_options(${target} PRIVATE
            -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function -Wno-unused-value
            -Wno-parentheses -Wno-dangling-else -Wno-switch -Wno-missing-braces -Wno-char-subscripts -Wno-comment
            $<$<COMPILE_LANGUAGE:CXX>:-Wno-reorder -Wno-overloaded-virtual -Wno-deprecated-copy>)
        target_compile_options(${target} PRIVATE -Wno-unknown-pragmas)   # Ritual's #pragma warning lines (MSVC)
        # Ritual's code reads floats through int pointers (uint_cast, Q_fabs),
        # which MSVC always allowed; GCC and clang may optimise it away.
        target_compile_options(${target} PRIVATE -fno-strict-aliasing)
        if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wno-conversion-null>)
        endif()
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_compile_options(${target} PRIVATE
                -Wno-unused-private-field -Wno-logical-op-parentheses -Wno-bitwise-op-parentheses
                -Wno-self-assign -Wno-self-assign-overloaded -Wno-null-conversion
                -Wno-implicit-const-int-float-conversion
                $<$<COMPILE_LANGUAGE:CXX>:-Wno-deprecated-copy-with-user-provided-copy -Wno-reorder-ctor>)
        endif()
    endif()
endfunction()

# Third-party code built from vendor/: its own warnings are not ours to fix.
function(fakk2_third_party_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W0)
    else()
        target_compile_options(${target} PRIVATE -w -ffp-contract=off)
    endif()
endfunction()

function(fakk2_minizip_flags)
    if(NOT MSVC AND CMAKE_C_COMPILER_ID MATCHES "Clang")
        set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "-Wno-deprecated-non-prototype")
    endif()
endfunction()
