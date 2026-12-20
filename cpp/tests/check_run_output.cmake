# Checks the main output of a C++ model run (phase 7 end-to-end test):
#   cmake -DFOLDER=<output folder> -DSTEPS=<N_STEPS> -P check_run_output.cmake
# Output-run1.csv must hold Java's header and one row per month 0..STEPS, in order, and the
# config must have been copied into the folder.
file(STRINGS "${FOLDER}/Output-run1.csv" lines)
list(LENGTH lines n)
math(EXPR expected "${STEPS} + 2")
if(NOT n EQUAL expected)
    message(FATAL_ERROR "Output-run1.csv has ${n} lines, expected ${expected} (header and months 0 to ${STEPS})")
endif()
list(GET lines 0 header)
if(NOT header MATCHES "^Model time; nNonBTLHomeless; ")
    message(FATAL_ERROR "unexpected header: ${header}")
endif()
foreach(t RANGE 0 ${STEPS})
    math(EXPR i "${t} + 1")
    list(GET lines ${i} row)
    if(NOT row MATCHES "^${t}; ")
        message(FATAL_ERROR "line ${i} is not month ${t}: ${row}")
    endif()
endforeach()
if(NOT EXISTS "${FOLDER}/config.properties")
    message(FATAL_ERROR "the config was not copied into ${FOLDER}")
endif()
