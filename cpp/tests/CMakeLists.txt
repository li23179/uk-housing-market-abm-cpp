include(FetchContent)

# Pinned release, verified by checksum so the build always uses exactly this code.
FetchContent_Declare(Catch2
        URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.16.1.tar.gz
        URL_HASH SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        SYSTEM)
FetchContent_MakeAvailable(Catch2)
list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)

# Java reference dumps (Phase 2): a committed archive produced by
# scripts/python/cpp_port/java_reference_fixture.py, extracted into the build tree at configure
# time and again whenever the archive changes.
set(HOUSING_JAVA_REFERENCE_ARCHIVE ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/java-reference.tar.xz)
set(HOUSING_JAVA_REFERENCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/java-reference)
file(REMOVE_RECURSE ${HOUSING_JAVA_REFERENCE_DIR})
file(ARCHIVE_EXTRACT INPUT ${HOUSING_JAVA_REFERENCE_ARCHIVE} DESTINATION ${HOUSING_JAVA_REFERENCE_DIR})
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${HOUSING_JAVA_REFERENCE_ARCHIVE})

add_executable(housing_tests
        cli/command_line_test.cpp
        support/reference_data.cpp
        support/statistics.cpp
        support/agent_world.cpp
        random/distributions_test.cpp
        utilities/utilities_test.cpp
        config/config_test.cpp
        data/data_test.cpp
        housing/housing_objects_test.cpp
        housing/agents_reference_test.cpp
        housing/agents_test.cpp)
target_include_directories(housing_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(housing_tests PRIVATE housing_core Catch2::Catch2WithMain)
get_filename_component(HOUSING_REPO_ROOT ${PROJECT_SOURCE_DIR}/.. ABSOLUTE)
target_compile_definitions(housing_tests PRIVATE
        HOUSING_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        HOUSING_JAVA_REFERENCE_DIR="${HOUSING_JAVA_REFERENCE_DIR}"
        HOUSING_REPO_ROOT="${HOUSING_REPO_ROOT}")
# List the tests when CTest runs rather than after every build, so a test binary that cannot
# start (e.g. a broken sanitizer runtime) fails the test run instead of hanging the build.
catch_discover_tests(housing_tests DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 30)

# End-to-end checks of the executable itself (exit codes and output), mirroring the Java CLI.
add_test(NAME executable_help_exits_zero COMMAND housing-model -help)
set_tests_properties(executable_help_exits_zero PROPERTIES
        PASS_REGULAR_EXPRESSION "usage: spatial-housing-model")

add_test(NAME executable_unknown_option_fails COMMAND housing-model -bogus)
set_tests_properties(executable_unknown_option_fails PROPERTIES WILL_FAIL TRUE)
