# Level 4 run isolation (phase 7), in separate processes:
#   cmake -DMODEL=<housing-model> -DCONFIG=<config with N_SIMS = 1> -DWORK=<folder> -P check_run_isolation.cmake
# Runs CONFIG with N_SIMS = 3 and SEED = 1 in one process, and with N_SIMS = 1 and SEED = 1, 2, 3
# in three processes (Java's simulationSeed: run n of a batch uses SEED + n - 1). Every file of
# run n must be identical to the single run's, and line n of each core indicator file must be the
# single run's file.
file(REMOVE_RECURSE "${WORK}")
file(READ "${CONFIG}" config)

function(run_model name seed nsims)
    string(REGEX REPLACE "\nSEED *= *-?[0-9]+" "\nSEED = ${seed}" text "${config}")
    string(REGEX REPLACE "\nN_SIMS *= *[0-9]+" "\nN_SIMS = ${nsims}" text "${text}")
    file(WRITE "${WORK}/${name}.properties" "${text}")
    execute_process(COMMAND "${MODEL}" -configFile "${WORK}/${name}.properties" -outputFolder "${WORK}/${name}" -dev
                    RESULT_VARIABLE result OUTPUT_QUIET)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${name}: housing-model exited with ${result}")
    endif()
endfunction()

run_model(multi 1 3)
foreach(n 1 2 3)
    run_model(single${n} ${n} 1)
    file(GLOB files RELATIVE "${WORK}/single${n}" "${WORK}/single${n}/*.csv")
    list(LENGTH files nfiles)
    if(nfiles LESS 16)
        message(FATAL_ERROR "single run ${n} wrote only ${nfiles} files")
    endif()
    foreach(file IN LISTS files)
        file(READ "${WORK}/single${n}/${file}" ours)
        if(file MATCHES "^coreIndicator-")
            file(STRINGS "${WORK}/multi/${file}" lines)
            math(EXPR i "${n} - 1")
            list(GET lines ${i} theirs)
        else()
            string(REPLACE "-run1." "-run${n}." multiFile "${file}")
            file(READ "${WORK}/multi/${multiFile}" theirs)
        endif()
        if(NOT ours STREQUAL theirs)
            message(FATAL_ERROR "run ${n}: ${file} differs between the batch and the separate process")
        endif()
    endforeach()
endforeach()
file(REMOVE_RECURSE "${WORK}")
