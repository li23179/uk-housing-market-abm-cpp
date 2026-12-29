cmake_minimum_required(VERSION 3.25)

project(HousingModel
    VERSION 0.1.0
    DESCRIPTION "C++ port of the UK housing market agent-based model"
    LANGUAGES CXX)

# C++ Version: 20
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
        -Wcast-align -Woverloaded-virtual -Wnull-dereference -Wimplicit-fallthrough)
    # Results are compared with the Java model statistically, not bit for bit (VERIFICATION.md),
    # so the compiler's default floating-point contraction is fine. Do not add -ffast-math: it
    # breaks NaN/infinity handling that the model relies on.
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
    # GCC warns that sanitizer instrumentation can cause false -Wmaybe-uninitialized warnings; with
    # ASan at -O1, GCC 15 gives them inside libstdc++'s <regex>. The ci preset (GCC at -O2, no
    # sanitizer) still checks this warning on the model's own code.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(housing_options INTERFACE -Wno-maybe-uninitialized)
    endif()
endif()

#--------------------------------------------------------------------------------------------------
# Boost.Math (header-only, standalone mode): the distributions' CDFs and inverse CDFs, which the
# model needs (reference prices, downpayments) and <random> does not provide.
#--------------------------------------------------------------------------------------------------
include(FetchContent)
# Pinned release, verified by checksum. SOURCE_SUBDIR points at a folder that does not exist so
# that only the headers are used: Boost.Math's own CMakeLists would also build its compiled TR1
# libraries and test suite.
FetchContent_Declare(boost_math
    URL https://github.com/boostorg/math/archive/refs/tags/boost-1.93.0.tar.gz
    URL_HASH SHA256=b4b0e2913c3436948f51258aee23ce7783da4905460ebec34ea5b30c878e5662
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR headers-only)
FetchContent_MakeAvailable(boost_math)
add_library(housing_boost_math INTERFACE)
target_include_directories(housing_boost_math SYSTEM INTERFACE ${boost_math_SOURCE_DIR}/include)
target_compile_definitions(housing_boost_math INTERFACE BOOST_MATH_STANDALONE=1)

#--------------------------------------------------------------------------------------------------
# Model libraries, one per layer (ARCHITECTURE.md, section 2). Each links only the layers below it:
#
#   utilities -> config -> data -> world (housing/contracts, markets, agents) -> collectors -> model
#   cli stands alone; main links cli, config and model.
#
# tests/check_layers.cmake (the layers test) fails if a file includes a header of a higher layer.
#--------------------------------------------------------------------------------------------------
find_package(Threads REQUIRED)

# A library of the model: its sources, the project's compiler options and the src/ include root
function(housing_add_layer name)
    add_library(${name} ${ARGN})
    target_include_directories(${name} PUBLIC src)
    target_link_libraries(${name} PUBLIC housing_options)
endfunction()

housing_add_layer(housing_utilities
    src/utilities/parse_number.cpp
    src/utilities/csv.cpp
    src/utilities/binned_data_double.cpp
    src/utilities/pdf.cpp)

housing_add_layer(housing_cli
    src/cli/command_line.cpp)

housing_add_layer(housing_config
    src/config/properties.cpp
    src/config/config.cpp)
target_link_libraries(housing_config PUBLIC housing_utilities)

housing_add_layer(housing_data
    src/data/demographics.cpp
    src/data/employment_income.cpp
    src/data/wealth.cpp
    src/data/government.cpp
    src/data/house_sale_market.cpp)
target_link_libraries(housing_data PUBLIC housing_config housing_boost_math)

# The simulated world. One library, because agents and markets call each other: households bid on
# the markets (through markets/market_interfaces.hpp) and the markets complete each sale or letting
# on the buying Household.
housing_add_layer(housing_world
    src/housing/contracts/payment_agreement.cpp
    src/housing/markets/housing_market_record.cpp
    src/housing/markets/housing_market.cpp
    src/housing/agents/government.cpp
    src/housing/agents/central_bank.cpp
    src/housing/agents/bank.cpp
    src/housing/agents/environment.cpp
    src/housing/agents/household_behaviour.cpp
    src/housing/agents/household.cpp
    src/housing/agents/construction.cpp
    src/housing/agents/demographics.cpp)
target_link_libraries(housing_world PUBLIC housing_data)

housing_add_layer(housing_collectors
    src/collectors/output_format.cpp
    src/collectors/housing_market_stats.cpp
    src/collectors/household_stats.cpp
    src/collectors/credit_supply.cpp
    src/collectors/core_indicators.cpp
    src/collectors/transaction_recorder.cpp
    src/collectors/micro_data_recorder.cpp
    src/collectors/recorder.cpp)
target_link_libraries(housing_collectors PUBLIC housing_world Threads::Threads)

housing_add_layer(housing_model
    src/model/model.cpp)
target_link_libraries(housing_model PUBLIC housing_collectors)

# Everything but main, under one name (the tests link it)
add_library(housing_core INTERFACE)
target_link_libraries(housing_core INTERFACE housing_model housing_cli)

set(HOUSING_LAYERS housing_utilities housing_cli housing_config housing_data housing_world
    housing_collectors housing_model)

add_executable(housing-model src/main.cpp)
target_link_libraries(housing-model PRIVATE housing_core)

# Link-time optimisation in Release builds: lets the compiler inline across source files (the hot
# getters and the market records' comparators). It does not change floating-point results; the
# output stays byte-identical (checked with scripts/python/cpp_port/same_output.py).
option(HOUSING_LTO "Use link-time optimisation in Release builds" ON)
if(HOUSING_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT _housing_ipo_supported OUTPUT _housing_ipo_error LANGUAGES CXX)
    if(_housing_ipo_supported)
        set_target_properties(${HOUSING_LAYERS} housing-model PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    else()
        message(WARNING "HOUSING_LTO: link-time optimisation is not supported here: ${_housing_ipo_error}")
    endif()
endif()

#--------------------------------------------------------------------------------------------------
# Tests
#--------------------------------------------------------------------------------------------------
if(HOUSING_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
