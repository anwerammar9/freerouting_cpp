cmake_minimum_required(VERSION 3.20)
project(freerouting VERSION 2.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0")
set(CMAKE_CXX_FLAGS_RELEASE "-O3")

option(BUILD_TESTS "Build unit tests" ON)

# `conan install` creates the CMakeDeps files for Release only; without this mapping the imported Boost/GTest targets
# have no include directories in a RelWithDebInfo build (gtest/gtest.h not found). Must precede find_package().
set(CMAKE_MAP_IMPORTED_CONFIG_RELWITHDEBINFO Release)

# ============== Sanitizers (T618) ==============
# One sanitizer family per build directory (address and thread cannot be combined), RelWithDebInfo:
#   -DFREEROUTING_SANITIZE=address,undefined   build-asan
#   -DFREEROUTING_SANITIZE=thread              build-tsan
# Sanitized binaries are 2-15x slower; run their ctest with `-LE parity` (the TraceTightener time limits change the
# routes). Runtime options and the commands are in CLAUDE.md ("Sanitizer builds").
set(FREEROUTING_SANITIZE "" CACHE STRING "Sanitizers to build with: address,undefined | thread | empty (none)")
set_property(CACHE FREEROUTING_SANITIZE PROPERTY STRINGS "" "address,undefined" "thread")
if(FREEROUTING_SANITIZE)
    if(FREEROUTING_SANITIZE MATCHES "thread" AND FREEROUTING_SANITIZE MATCHES "address")
        message(FATAL_ERROR "FREEROUTING_SANITIZE: 'thread' and 'address' cannot be combined, use one build directory each")
    endif()
    message(STATUS "Sanitizers: -fsanitize=${FREEROUTING_SANITIZE}")
    add_compile_options(-fsanitize=${FREEROUTING_SANITIZE} -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=${FREEROUTING_SANITIZE})
endif()

include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
)

find_package(Threads REQUIRED)

# ============== Dependencies (installed via Conan, see conanfile.txt) ==============
# Boost is used header-only (boost::multiprecision::cpp_int) by the geometry
# rational types (RationalPoint / RationalVector / BigIntDirection).
find_package(Boost REQUIRED)

# ============== Include subdirectories for each package ==============
add_subdirectory(src/core)
add_subdirectory(src/core/scoring)
add_subdirectory(src/datastructures)
add_subdirectory(src/logger)
add_subdirectory(src/rules)
add_subdirectory(src/geometry)
add_subdirectory(src/board)
add_subdirectory(src/drc)
add_subdirectory(src/interactive)
add_subdirectory(src/autoroute)
add_subdirectory(src/settings)
add_subdirectory(src/debug)
add_subdirectory(src/constants)
add_subdirectory(src/management)

# Empty packages (not yet migrated)
# add_subdirectory(src/boardgraphics)

add_subdirectory(src/designforms)

# ============== Main Executable ==============
add_executable(freerouting src/main.cpp src/Freerouting.cpp)

target_link_libraries(freerouting PRIVATE
    $<LINK_GROUP:RESCAN,freerouting_management,freerouting_designforms,freerouting_debug,freerouting_settings,freerouting_board,freerouting_interactive,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_geometry,freerouting_rules,freerouting_datastructures,freerouting_logger,freerouting_core,freerouting_constants>
    Threads::Threads
)

# ============== Test ==============
if(BUILD_TESTS)
    enable_testing()

    find_package(GTest REQUIRED)
    include(GoogleTest)

    add_executable(test_main src/test_main.cpp)
    target_link_libraries(test_main PRIVATE freerouting_core freerouting_logger freerouting_constants)
    add_test(NAME test_main COMMAND test_main)

    add_subdirectory(tests)
endif()
# Developer tool: dumps the DSN lexer token stream (compare with the Java lexer).
add_executable(dsn_token_dump tools/dsn_token_dump/main.cpp)
target_include_directories(dsn_token_dump PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(dsn_token_dump PRIVATE
    $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_geometry,freerouting_rules,freerouting_datastructures,freerouting_logger,freerouting_core,freerouting_constants>)
