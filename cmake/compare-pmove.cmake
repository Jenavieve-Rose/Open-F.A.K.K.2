# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - T3.9: runs the -O0 and -O2 builds of fakkpmovereplay and
# requires identical output.
#   cmake -DDEBUG_EXE=... -DRELEASE_EXE=... -P compare-pmove.cmake
execute_process(COMMAND "${DEBUG_EXE}" OUTPUT_VARIABLE debug_out RESULT_VARIABLE debug_rc)
execute_process(COMMAND "${RELEASE_EXE}" OUTPUT_VARIABLE release_out RESULT_VARIABLE release_rc)
if(NOT debug_rc EQUAL 0 OR NOT release_rc EQUAL 0)
    message(FATAL_ERROR "fakkpmovereplay failed: ${debug_rc} ${release_rc}")
endif()
message("-O0:\n${debug_out}-O2:\n${release_out}")
if(NOT debug_out STREQUAL release_out)
    message(FATAL_ERROR "Pmove results differ between -O0 and -O2")
endif()
string(REGEX MATCHALL "\n" lines "${debug_out}")
list(LENGTH lines count)
if(NOT count EQUAL 6)
    message(FATAL_ERROR "expected 6 streams, got ${count}")
endif()
