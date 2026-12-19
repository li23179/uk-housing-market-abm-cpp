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
        # Shared test helpers
        support/reference_data.cpp            # reading the Java reference dumps
        support/statistics.cpp                # KS and chi-square statistics
        support/agent_world.cpp               # test environment for the agents (phase 4)

        # Phase 1: skeleton and command line                            [phase1]
        cli/command_line_test.cpp

        # Phase 2: Config, utilities, random numbers and distributions  [phase2]
        config/config_test.cpp
        utilities/utilities_test.cpp
        random/distributions_test.cpp

        # Phase 3: input data and simple model objects                  [phase3]
        data/data_test.cpp
        housing/housing_objects_test.cpp

        # Phase 4: agents                                               [phase4]
        housing/agents_reference_test.cpp
        housing/agents_test.cpp

        # Phase 5: markets                                              [phase5]
        housing/markets_reference_test.cpp
        housing/markets_test.cpp

        # Phase 6: collectors and output                                [phase6]
        collectors/collectors_reference_test.cpp
        collectors/output_format_test.cpp
        collectors/collectors_test.cpp)
target_include_directories(housing_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(housing_tests PRIVATE housing_core Catch2::Catch2WithMain)
get_filename_component(HOUSING_REPO_ROOT ${PROJECT_SOURCE_DIR}/.. ABSOLUTE)
target_compile_definitions(housing_tests PRIVATE
        HOUSING_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        HOUSING_JAVA_REFERENCE_DIR="${HOUSING_JAVA_REFERENCE_DIR}"
        HOUSING_REPO_ROOT="${HOUSING_REPO_ROOT}")
# List the tests when CTest runs rather than after every build, so a test binary that cannot
# start (e.g. a broken sanitizer runtime) fails the test run instead of hanging the build.
#
# Every test case carries a [phaseN] tag for the porting phase it belongs to; ADD_TAGS_AS_LABELS
# turns the tags into CTest labels, so `ctest -L phase4` runs one phase. Catch2 always lists the
# tests by name, so one discovery would number them alphabetically. Instead each phase is
# discovered on its own, in phase order: CTest then numbers and runs the tests phase by phase
# (alphabetically within a phase). Add a phase here when its first test is written.
set(HOUSING_TEST_PHASES 1 2 3 4 5 6)

set(housing_discover_args DISCOVERY_MODE PRE_TEST DISCOVERY_TIMEOUT 30 ADD_TAGS_AS_LABELS)
set(housing_no_phase_spec "")
foreach(phase IN LISTS HOUSING_TEST_PHASES)
    catch_discover_tests(housing_tests TEST_SPEC "[phase${phase}]" ${housing_discover_args})
    string(APPEND housing_no_phase_spec "~[phase${phase}]")

    if(phase EQUAL 1)
        # Phase 1 also has end-to-end checks of the executable itself (exit codes and output),
        # mirroring the Java CLI. A plain add_test() would put them after every discovered test,
        # so they are written to a file that CTest includes right after phase 1's Catch2 tests.
        set(housing_exe_tests "${CMAKE_CURRENT_BINARY_DIR}/executable_tests")
        file(GENERATE OUTPUT "${housing_exe_tests}-$<CONFIG>.cmake" CONTENT [==[
add_test([=[executable_help_exits_zero]=] "$<TARGET_FILE:housing-model>" -help)
set_tests_properties([=[executable_help_exits_zero]=] PROPERTIES
        LABELS phase1 PASS_REGULAR_EXPRESSION "usage: spatial-housing-model")
add_test([=[executable_unknown_option_fails]=] "$<TARGET_FILE:housing-model>" -bogus)
set_tests_properties([=[executable_unknown_option_fails]=] PROPERTIES LABELS phase1 WILL_FAIL TRUE)
]==])
        get_property(housing_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
        if(housing_multi_config)
            file(WRITE "${housing_exe_tests}.cmake"
                    "include(\"${housing_exe_tests}-\${CTEST_CONFIGURATION_TYPE}.cmake\")\n")
        else()
            file(WRITE "${housing_exe_tests}.cmake"
                    "include(\"${housing_exe_tests}-${CMAKE_BUILD_TYPE}.cmake\")\n")
        endif()
        set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${housing_exe_tests}.cmake")
    endif()
endforeach()
# Any test without a phase tag comes last, so a missing tag never drops a test from the run.
catch_discover_tests(housing_tests TEST_SPEC "${housing_no_phase_spec}" ${housing_discover_args})

# Runs the tests phase by phase, with a heading before each phase and a summary at the end:
#   cmake --build --preset ci --target test-by-phase
add_custom_target(test-by-phase
        COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run_by_phase.sh --test-dir ${CMAKE_BINARY_DIR}
        DEPENDS housing_tests housing-model
        USES_TERMINAL
        COMMENT "Running the tests by phase")
