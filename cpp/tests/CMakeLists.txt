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
        collectors/collectors_test.cpp

        # Phase 7: main loop                                            [phase7]
        # Phase 9: parallel seeds (in model_test.cpp, command_line_test.cpp) [phase9]
        model/model_test.cpp)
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
set(HOUSING_TEST_PHASES 1 2 3 4 5 6 7 9)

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
    elseif(phase EQUAL 7)
        # Phase 7 runs the executable end to end on v4.26, with its data paths made absolute, a
        # small population and 24 months, and checks it finishes and writes its main output.
        file(READ ${HOUSING_REPO_ROOT}/input-data-versions/v4.26/config.properties housing_config)
        string(REPLACE "\"src/main/resources/" "\"${HOUSING_REPO_ROOT}/input-data-versions/v4.26/"
                housing_config "${housing_config}")
        string(REGEX REPLACE "\nN_STEPS *= *[0-9]+" "\nN_STEPS = 24" housing_config "${housing_config}")
        string(REGEX REPLACE "\nTARGET_POPULATION *= *[0-9]+" "\nTARGET_POPULATION = 1000"
                housing_config "${housing_config}")
        set(housing_run_config "${CMAKE_CURRENT_BINARY_DIR}/executable-run/config.properties")
        file(WRITE "${housing_run_config}" "${housing_config}")
        # Run isolation: 120 months with every output on (transactions from month 0)
        string(REGEX REPLACE "\nN_STEPS *= *[0-9]+" "\nN_STEPS = 120" housing_isolation "${housing_config}")
        string(REGEX REPLACE "\nTIME_TO_START_RECORDING_TRANSACTIONS *= *[0-9]+"
                "\nTIME_TO_START_RECORDING_TRANSACTIONS = 0" housing_isolation "${housing_isolation}")
        string(REGEX REPLACE "(\nrecord[A-Za-z]+) *= *false" "\\1 = true" housing_isolation "${housing_isolation}")
        set(housing_isolation_config "${CMAKE_CURRENT_BINARY_DIR}/executable-run/isolation.properties")
        file(WRITE "${housing_isolation_config}" "${housing_isolation}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                ${HOUSING_REPO_ROOT}/input-data-versions/v4.26/config.properties)
        set(housing_run_out "${CMAKE_CURRENT_BINARY_DIR}/executable-run/output")
        set(housing_run_tests "${CMAKE_CURRENT_BINARY_DIR}/executable_run_tests")
        file(GENERATE OUTPUT "${housing_run_tests}-$<CONFIG>.cmake" CONTENT "
add_test([=[executable_runs_a_simulation]=] \"$<TARGET_FILE:housing-model>\" -configFile \"${housing_run_config}\" -outputFolder \"${housing_run_out}\" -dev)
set_tests_properties([=[executable_runs_a_simulation]=] PROPERTIES
        LABELS phase7 PASS_REGULAR_EXPRESSION \"Simulation: 1, time: 0.*Computing time\")
add_test([=[executable_wrote_its_output]=] \"${CMAKE_COMMAND}\" -DFOLDER=${housing_run_out} -DSTEPS=24 -P \"${CMAKE_CURRENT_SOURCE_DIR}/check_run_output.cmake\")
set_tests_properties([=[executable_wrote_its_output]=] PROPERTIES LABELS phase7 DEPENDS executable_runs_a_simulation)
add_test([=[executable_runs_are_isolated]=] \"${CMAKE_COMMAND}\" -DMODEL=$<TARGET_FILE:housing-model> -DCONFIG=${housing_isolation_config} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/executable-isolation -P \"${CMAKE_CURRENT_SOURCE_DIR}/check_run_isolation.cmake\")
set_tests_properties([=[executable_runs_are_isolated]=] PROPERTIES LABELS phase7)
")
        if(housing_multi_config)
            file(WRITE "${housing_run_tests}.cmake"
                    "include(\"${housing_run_tests}-\${CTEST_CONFIGURATION_TYPE}.cmake\")\n")
        else()
            file(WRITE "${housing_run_tests}.cmake"
                    "include(\"${housing_run_tests}-${CMAKE_BUILD_TYPE}.cmake\")\n")
        endif()
        set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${housing_run_tests}.cmake")
    elseif(phase EQUAL 9)
        # Phase 9 runs the executable with -threads: the isolation config of phase 7 (120 months,
        # every output on) with 4 runs at 1, 2 and 4 threads must give identical files
        set(housing_thread_tests "${CMAKE_CURRENT_BINARY_DIR}/executable_thread_tests")
        file(GENERATE OUTPUT "${housing_thread_tests}-$<CONFIG>.cmake" CONTENT "
add_test([=[executable_output_independent_of_threads]=] \"${CMAKE_COMMAND}\" -DMODEL=$<TARGET_FILE:housing-model> -DCONFIG=${housing_isolation_config} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/executable-threads -P \"${CMAKE_CURRENT_SOURCE_DIR}/check_thread_invariance.cmake\")
set_tests_properties([=[executable_output_independent_of_threads]=] PROPERTIES LABELS phase9)
add_test([=[executable_rejects_zero_threads]=] \"$<TARGET_FILE:housing-model>\" -threads 0)
set_tests_properties([=[executable_rejects_zero_threads]=] PROPERTIES LABELS phase9 WILL_FAIL TRUE)
")
        if(housing_multi_config)
            file(WRITE "${housing_thread_tests}.cmake"
                    "include(\"${housing_thread_tests}-\${CTEST_CONFIGURATION_TYPE}.cmake\")\n")
        else()
            file(WRITE "${housing_thread_tests}.cmake"
                    "include(\"${housing_thread_tests}-${CMAKE_BUILD_TYPE}.cmake\")\n")
        endif()
        set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${housing_thread_tests}.cmake")
    endif()
endforeach()
# Any test without a phase tag comes last, so a missing tag never drops a test from the run.
catch_discover_tests(housing_tests TEST_SPEC "${housing_no_phase_spec}" ${housing_discover_args})

# The code's layers (ARCHITECTURE.md, section 2): no source file includes a header of a higher layer.
# Part of the project structure, so labelled phase1 too (run_by_phase.sh runs phase labels only).
add_test(NAME source_layers_respected
        COMMAND ${CMAKE_COMMAND} -DSRC=${PROJECT_SOURCE_DIR}/src -P ${CMAKE_CURRENT_SOURCE_DIR}/check_layers.cmake)
set_tests_properties(source_layers_respected PROPERTIES LABELS "phase1;layers")

# Runs the tests phase by phase, with a heading before each phase and a summary at the end:
#   cmake --build --preset ci --target test-by-phase
add_custom_target(test-by-phase
        COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/run_by_phase.sh --test-dir ${CMAKE_BINARY_DIR}
        DEPENDS housing_tests housing-model
        USES_TERMINAL
        COMMENT "Running the tests by phase")
