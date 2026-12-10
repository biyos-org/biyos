file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

function(run code)
    execute_process(
        COMMAND "${PROGRAM}" ${ARGN}
        WORKING_DIRECTORY "${WORK}"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(NOT result STREQUAL code)
        message(FATAL_ERROR "biyos ${ARGN}: exit ${result}, expected ${code}\n${out}${err}")
    endif()
    string(REPLACE "\r\n" "\n" out "${out}")
    string(REPLACE "\r\n" "\n" err "${err}")
    set(out "${out}" PARENT_SCOPE)
    set(err "${err}" PARENT_SCOPE)
endfunction()

function(expect_same first second)
    file(SHA256 "${WORK}/${first}" one)
    file(SHA256 "${WORK}/${second}" two)
    if(NOT one STREQUAL two)
        file(READ "${WORK}/${first}" text_one)
        file(READ "${WORK}/${second}" text_two)
        message(FATAL_ERROR "${first} and ${second} differ\n${text_one}\n${text_two}")
    endif()
endfunction()

function(expect_match text pattern)
    if(NOT text MATCHES "${pattern}")
        message(FATAL_ERROR "'${text}' does not match '${pattern}'")
    endif()
endfunction()
