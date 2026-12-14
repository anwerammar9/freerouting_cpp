# Parity test (T619): route one board with the C++ binary and compare the SES byte for byte with the SES that
# Java 2.1 wrote for the same DSN (tests/data/expected/parity/<board>.java21.ses, see tools/parity_regen.sh).
#
# Run as:  cmake -DFREEROUTING=<exe> -DDSN=<board.dsn> -DEXPECTED=<expected.ses> -DWORK_DIR=<scratch dir>
#                [-DTIMEOUT=<seconds>] [-DREFERENCE=<name>] -P compare_ses.cmake
# REFERENCE names the source of EXPECTED in the messages: java-2.1 (default) or c++-baseline (regression tests,
# whose expected file is an earlier C++ SES of a board that does not match Java yet).
#
# The run sees nothing but a copy of the DSN: no sibling .rules/.ses files, a fresh user data path, and a
# working directory inside WORK_DIR. `-mt 1` is the same flag the Java reference was made with; the optimizer
# threads stay at their default on both sides (their result does not depend on the thread count, T613/T614).
# On a difference the script prints the first differing line and the wire/via counts of both files.

foreach(var FREEROUTING DSN EXPECTED WORK_DIR)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "compare_ses.cmake: -D${var}=... is required")
    endif()
endforeach()
if(NOT DEFINED REFERENCE)
    set(REFERENCE "java-2.1")
endif()
if(NOT DEFINED TIMEOUT)
    set(TIMEOUT 120)
endif()
foreach(var FREEROUTING DSN EXPECTED)
    if(NOT EXISTS "${${var}}")
        message(FATAL_ERROR "compare_ses.cmake: ${var} does not exist: ${${var}}")
    endif()
endforeach()

get_filename_component(board "${DSN}" NAME_WE)
set(input_dir "${WORK_DIR}/input")
set(user_data "${WORK_DIR}/user_data")
set(actual "${WORK_DIR}/${board}.cpp.ses")
set(log_file "${WORK_DIR}/${board}.log")

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${input_dir}" "${user_data}")
file(COPY "${DSN}" DESTINATION "${input_dir}")

execute_process(
    COMMAND "${FREEROUTING}" -de "${input_dir}/${board}.dsn" -do "${actual}" -mt 1 "--user_data_path=${user_data}"
    WORKING_DIRECTORY "${WORK_DIR}"
    RESULT_VARIABLE run_result
    OUTPUT_FILE "${log_file}"
    ERROR_FILE "${log_file}"
    TIMEOUT ${TIMEOUT})
if(NOT run_result STREQUAL "0")
    message(FATAL_ERROR "${board}: freerouting did not finish cleanly (result: ${run_result}, timeout ${TIMEOUT} s); "
                        "log: ${log_file}")
endif()
if(NOT EXISTS "${actual}")
    message(FATAL_ERROR "${board}: freerouting exited 0 but wrote no SES; log: ${log_file}")
endif()

execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${EXPECTED}" "${actual}" RESULT_VARIABLE differs)
if(differs EQUAL 0)
    message(STATUS "${board}: SES identical to the ${REFERENCE} SES (${EXPECTED})")
    return()
endif()

# ---- Difference: report where, and how far the routes are apart ----
# The files are split into lines on "\n"; the characters that CMake lists treat specially are masked first.
function(read_lines path out_var)
    file(READ "${path}" text)
    string(REPLACE ";" "<SEMI>" text "${text}")
    string(REPLACE "[" "<LBRACKET>" text "${text}")
    string(REPLACE "]" "<RBRACKET>" text "${text}")
    string(REPLACE "\n" ";" text "${text}")
    set(${out_var} "${text}" PARENT_SCOPE)
endfunction()

function(unmask text out_var)
    string(REPLACE "<SEMI>" ";" text "${text}")
    string(REPLACE "<LBRACKET>" "[" text "${text}")
    string(REPLACE "<RBRACKET>" "]" text "${text}")
    set(${out_var} "${text}" PARENT_SCOPE)
endfunction()

# Number of `(wire` / `(via` records inside (network_out ...), the same count as tools/e2e_compare.sh.
function(count_records path out_wires out_vias)
    file(READ "${path}" text)
    string(FIND "${text}" "(network_out" start)
    if(start GREATER_EQUAL 0)
        string(SUBSTRING "${text}" ${start} -1 text)
    endif()
    string(REGEX MATCHALL "\n[ \t]*\\(wire[ \t\n]" wires "${text}")
    string(REGEX MATCHALL "\n[ \t]*\\(via[ \t\n]" vias "${text}")
    list(LENGTH wires wire_count)
    list(LENGTH vias via_count)
    set(${out_wires} ${wire_count} PARENT_SCOPE)
    set(${out_vias} ${via_count} PARENT_SCOPE)
endfunction()

read_lines("${EXPECTED}" expected_lines)
read_lines("${actual}" actual_lines)
list(LENGTH expected_lines expected_count)
list(LENGTH actual_lines actual_count)
if(expected_count LESS actual_count)
    set(common ${expected_count})
else()
    set(common ${actual_count})
endif()

set(first_diff "")
set(line_no 0)
while(line_no LESS common)
    list(GET expected_lines ${line_no} expected_line)
    list(GET actual_lines ${line_no} actual_line)
    if(NOT expected_line STREQUAL actual_line)
        math(EXPR shown "${line_no} + 1")
        unmask("${expected_line}" expected_line)
        unmask("${actual_line}" actual_line)
        set(first_diff "first difference at line ${shown}:\n  expected: ${expected_line}\n  c++     : ${actual_line}")
        break()
    endif()
    math(EXPR line_no "${line_no} + 1")
endwhile()
if(first_diff STREQUAL "")
    if(expected_count EQUAL actual_count)
        set(first_diff "the lines are equal; the files differ only in line endings or the final newline")
    else()
        set(first_diff "the first ${common} lines are equal; one file is longer")
    endif()
endif()

count_records("${EXPECTED}" expected_wires expected_vias)
count_records("${actual}" actual_wires actual_vias)

message(FATAL_ERROR
    "${board}: the C++ SES differs from the ${REFERENCE} SES\n"
    "  ${first_diff}\n"
    "  lines: expected ${expected_count}, c++ ${actual_count}\n"
    "  wires: expected ${expected_wires}, c++ ${actual_wires}\n"
    "  vias : expected ${expected_vias}, c++ ${actual_vias}\n"
    "  expected: ${EXPECTED}\n"
    "  actual  : ${actual}\n"
    "  log     : ${log_file}\n"
    "If the change in routing is intended, regenerate the expected file with tools/parity_regen.sh "
    "(with --cpp for a c++-baseline).")
