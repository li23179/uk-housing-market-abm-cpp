# Checks that the model's source files include only headers of their own layer or of the layers
# below it (ARCHITECTURE.md, section 2):
#
#   utilities, cli  (the bottom; cli stands alone)
#   config          -> utilities
#   data            -> config, utilities
#   housing/contracts -> data, config, utilities
#   housing/markets   -> housing/contracts, housing/agents (.cpp files only), data, config, utilities
#   housing/agents    -> housing/contracts, housing/markets, data, config, utilities
#   collectors      -> housing/*, data, config, utilities
#   model           -> collectors, housing/*, data, config, utilities
#   main.cpp        -> anything
#
# Markets and agents call each other (one library, housing_world), but only market .cpp files may
# include agent headers, so the agents' definitions never leak into what the markets declare.
#
#   cmake -DSRC=<cpp/src> -P check_layers.cmake

if(NOT SRC)
    message(FATAL_ERROR "check_layers: pass -DSRC=<the cpp/src folder>")
endif()

set(lower_utilities "")
set(lower_cli "")
set(lower_config utilities)
set(lower_data config utilities)
set(lower_housing/contracts data config utilities)
set(lower_housing/markets housing/contracts housing/agents data config utilities)
set(lower_housing/agents housing/contracts housing/markets data config utilities)
set(lower_collectors housing/contracts housing/markets housing/agents data config utilities)
set(lower_model collectors housing/contracts housing/markets housing/agents data config utilities)
set(layers utilities cli config data housing/contracts housing/markets housing/agents collectors model)

# The layer of a path relative to src/ (housing/ is split by its sub-folder)
function(layer_of path out)
    if(path STREQUAL "main.cpp")
        set(${out} main PARENT_SCOPE)
    elseif(path MATCHES "^housing/([a-z_]+)/")
        set(${out} "housing/${CMAKE_MATCH_1}" PARENT_SCOPE)
    elseif(path MATCHES "^([a-z_]+)/")
        set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
    else()
        set(${out} "" PARENT_SCOPE)
    endif()
endfunction()

file(GLOB_RECURSE files RELATIVE "${SRC}" "${SRC}/*.hpp" "${SRC}/*.cpp")
list(SORT files)
set(violations "")
set(checked 0)
foreach(file IN LISTS files)
    layer_of("${file}" from)
    if(from STREQUAL "main")
        continue()
    endif()
    if(NOT from IN_LIST layers)
        string(APPEND violations "\n  ${file}: not in any layer (add its folder to check_layers.cmake)")
        continue()
    endif()
    math(EXPR checked "${checked} + 1")
    file(STRINGS "${SRC}/${file}" includes REGEX "^[ \t]*#[ \t]*include[ \t]*\"")
    foreach(line IN LISTS includes)
        string(REGEX REPLACE "^[ \t]*#[ \t]*include[ \t]*\"([^\"]+)\".*" "\\1" header "${line}")
        layer_of("${header}" to)
        if(to STREQUAL "" OR to STREQUAL from)
            continue()
        endif()
        if(NOT to IN_LIST lower_${from})
            string(APPEND violations "\n  ${file} (${from}) includes ${header} (${to}), a higher or unrelated layer")
        elseif(from STREQUAL "housing/markets" AND to STREQUAL "housing/agents" AND file MATCHES "\\.hpp$")
            string(APPEND violations "\n  ${file}: a market header includes ${header}; only market .cpp files may include agents")
        endif()
    endforeach()
endforeach()

if(violations)
    message(FATAL_ERROR "Layer violations:${violations}")
endif()
message(STATUS "check_layers: ${checked} files, every include goes to the same or a lower layer")
