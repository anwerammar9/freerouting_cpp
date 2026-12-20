# DRC report test (T701): run `freerouting -de <dsn> [<ses>] -drc <out.json>` and compare the report line by line with
# the one Java 2.1 wrote for the same inputs (tests/data/expected/drc/<board>.java21.drc.json), except the "date" line.
#
# Run as:  cmake -DFREEROUTING=<exe> -DDSN=<board.dsn> [-DSES=<board.ses>] -DEXPECTED=<expected.json>
#                -DWORK_DIR=<scratch dir> -P compare_drc.cmake
#
# Like compare_ses.cmake the run sees only a copy of the DSN (no sibling .rules) and a fresh user data path.

foreach(var FREEROUTING DSN EXPECTED WORK_DIR)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "compare_drc.cmake: -D${var}=... is required")
    endif()
endforeach()

get_filename_component(board "${DSN}" NAME_WE)
set(input_dir "${WORK_DIR}/input")
set(user_data "${WORK_DIR}/user_data")
set(actual "${WORK_DIR}/${board}.cpp.drc.json")
file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${input_dir}" "${user_data}")
file(COPY "${DSN}" DESTINATION "${input_dir}")

set(session_args)
if(DEFINED SES)
    set(session_args "${SES}")
endif()
execute_process(
    COMMAND "${FREEROUTING}" -de "${input_dir}/${board}.dsn" ${session_args} -drc "${actual}"
            "--user_data_path=${user_data}"
    WORKING_DIRECTORY "${WORK_DIR}"
    RESULT_VARIABLE run_result
    OUTPUT_FILE "${WORK_DIR}/${board}.log"
    ERROR_FILE "${WORK_DIR}/${board}.log")
if(NOT run_result EQUAL 0 OR NOT EXISTS "${actual}")
    message(FATAL_ERROR "freerouting -drc failed (exit ${run_result}), see ${WORK_DIR}/${board}.log")
endif()

# Whole-file comparison: CMake lists cannot hold JSON lines ('[' and ']' change how a list splits), so the files
# are compared as strings and only split into lines (with the brackets escaped) to report the first difference.
file(READ "${EXPECTED}" expected_text)
file(READ "${actual}" actual_text)
foreach(var expected_text actual_text)
    string(REGEX REPLACE "\n  \"date\": [^\n]*" "" ${var} "${${var}}")
    string(REGEX REPLACE "\n$" "" ${var} "${${var}}")
endforeach()
if(expected_text STREQUAL actual_text)
    string(LENGTH "${actual_text}" length)
    message(STATUS "DRC report equals the Java report (${length} characters without the date)")
    return()
endif()
foreach(var expected_text actual_text)
    string(REPLACE "[" "<" ${var} "${${var}}")
    string(REPLACE "]" ">" ${var} "${${var}}")
    string(REPLACE ";" "," ${var} "${${var}}")
    string(REPLACE "\n" ";" ${var} "${${var}}")
endforeach()
list(LENGTH expected_text expected_count)
list(LENGTH actual_text actual_count)
set(line 0)
foreach(i RANGE 0 ${expected_count})
    set(e "<missing>")
    set(a "<missing>")
    if(i LESS expected_count)
        list(GET expected_text ${i} e)
    endif()
    if(i LESS actual_count)
        list(GET actual_text ${i} a)
    endif()
    if(NOT e STREQUAL a)
        math(EXPR line "${i} + 1")
        break()
    endif()
endforeach()
message(FATAL_ERROR "DRC report differs at line ${line} (without the date line, [ ] shown as < >):\n"
                    "  java: ${e}\n  c++:  ${a}")
