# Level 4 thread-count invariance (phase 9), through the executable:
#   cmake -DMODEL=<housing-model> -DCONFIG=<config> -DWORK=<folder> -P check_thread_invariance.cmake
# Runs CONFIG with N_SIMS = 4 at -threads 1, 2 and 4. Every file must be identical to the
# one-thread run's, and the runs must differ from each other.
file(REMOVE_RECURSE "${WORK}")
file(READ "${CONFIG}" config)
string(REGEX REPLACE "\nN_SIMS *= *[0-9]+" "\nN_SIMS = 4" config "${config}")
file(WRITE "${WORK}/config.properties" "${config}")

foreach(threads 1 2 4)
    execute_process(COMMAND "${MODEL}" -configFile "${WORK}/config.properties" -outputFolder "${WORK}/threads${threads}"
                            -dev -threads ${threads}
                    RESULT_VARIABLE result OUTPUT_QUIET)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "-threads ${threads}: housing-model exited with ${result}")
    endif()
endforeach()

file(GLOB files RELATIVE "${WORK}/threads1" "${WORK}/threads1/*")
list(LENGTH files nfiles)
if(nfiles LESS 36)  # 4 runs x 5 files, 15 core indicator files, the config
    message(FATAL_ERROR "the one-thread run wrote only ${nfiles} files")
endif()
file(READ "${WORK}/threads1/Output-run1.csv" run1)
file(READ "${WORK}/threads1/Output-run2.csv" run2)
if(run1 STREQUAL run2)
    message(FATAL_ERROR "runs 1 and 2 are identical, so the comparison could not tell runs apart")
endif()
foreach(threads 2 4)
    file(GLOB theirs RELATIVE "${WORK}/threads${threads}" "${WORK}/threads${threads}/*")
    if(NOT theirs STREQUAL files)
        message(FATAL_ERROR "-threads ${threads} wrote other files: ${theirs}")
    endif()
    foreach(file IN LISTS files)
        file(SHA256 "${WORK}/threads1/${file}" a)
        file(SHA256 "${WORK}/threads${threads}/${file}" b)
        if(NOT a STREQUAL b)
            message(FATAL_ERROR "-threads ${threads}: ${file} differs from the one-thread run's")
        endif()
    endforeach()
endforeach()
file(REMOVE_RECURSE "${WORK}")
