cmake_minimum_required(VERSION 3.25)

project(HousingModel
        VERSION 0.1.0
        DESCRIPTION "C++ port of the UK housing market agent-based model"
        LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(HOUSING_BUILD_TESTS "Build the unit tests" ON)
option(HOUSING_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(HOUSING_SANITIZE "" CACHE STRING "Sanitizers to enable, e.g. 'address;undefined' or 'thread'")

#--------------------------------------------------------------------------------------------------
# Compiler options shared by every target of the project (not applied to third-party code)
#--------------------------------------------------------------------------------------------------
add_library(housing_options INTERFACE)

if(MSVC)
    target_compile_options(housing_options INTERFACE /W4 /permissive- /fp:precise)
    if(HOUSING_WARNINGS_AS_ERRORS)
        target_compile_options(housing_options INTERFACE /WX)
    endif()
else()
    target_compile_options(housing_options INTERFACE
            -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Wold-style-cast
            -Wcast-align -Woverloaded-virtual -Wnull-dereference -Wimplicit-fallthrough
            # Java semantics: Java never fuses a*b+c into a single fused multiply-add (one rounding);
            # it always rounds after the multiply and after the add. Compilers may contract by default
            # (clang does on arm64), which changes results in the last bit and breaks bit-exact
            # comparison with the Java golden master. Never remove this, and never use -ffast-math.
            -ffp-contract=off)
    if(HOUSING_WARNINGS_AS_ERRORS)
        target_compile_options(housing_options INTERFACE -Werror)
    endif()
endif()

option(HOUSING_ALLOW_APPLE_ASAN_TSAN
       "Allow AddressSanitizer/ThreadSanitizer with Apple clang (broken on macOS 26 with Apple clang 17)" OFF)

if(HOUSING_SANITIZE)
    if(MSVC)
        message(FATAL_ERROR "HOUSING_SANITIZE is only supported with GCC/Clang")
    endif()
    # With Apple clang 17 on macOS 26, an ASan binary spins forever during runtime start-up (before
    # main) and a TSan binary segfaults, even for an empty program. The spinning processes are not
    # reliably stopped by CTest timeouts, so refuse the configuration instead of hanging test runs.
    # Run these sanitizers on Linux (CI does), or set HOUSING_ALLOW_APPLE_ASAN_TSAN=ON to try anyway.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang" AND NOT HOUSING_ALLOW_APPLE_ASAN_TSAN
       AND ("address" IN_LIST HOUSING_SANITIZE OR "thread" IN_LIST HOUSING_SANITIZE))
        message(FATAL_ERROR
            "AddressSanitizer/ThreadSanitizer do not work with Apple clang ${CMAKE_CXX_COMPILER_VERSION} on "
            "this macOS (the binaries hang or crash before main). Use the 'ubsan' preset locally and run "
            "'asan'/'tsan' on Linux (the C++ CI does), or configure with -DHOUSING_ALLOW_APPLE_ASAN_TSAN=ON "
            "to try anyway.")
    endif()
    list(JOIN HOUSING_SANITIZE "," _sanitizers)
    target_compile_options(housing_options INTERFACE
            -fsanitize=${_sanitizers} -fno-omit-frame-pointer -fno-sanitize-recover=all)
    target_link_options(housing_options INTERFACE -fsanitize=${_sanitizers})
endif()

#--------------------------------------------------------------------------------------------------
# Model library (everything except main) and the executable
#--------------------------------------------------------------------------------------------------
add_library(housing_core
        src/cli/command_line.cpp)
target_include_directories(housing_core PUBLIC src)
target_link_libraries(housing_core PUBLIC housing_options)

add_executable(housing-model src/main.cpp)
target_link_libraries(housing-model PRIVATE housing_core)

#--------------------------------------------------------------------------------------------------
# Tests
#--------------------------------------------------------------------------------------------------
if(HOUSING_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
