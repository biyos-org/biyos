function(add_run name file)
    add_test(NAME ProgramTest.${name}
        COMMAND ${CMAKE_COMMAND}
            -D PROGRAM=$<TARGET_FILE:biyos>
            -D WORK=${CMAKE_CURRENT_BINARY_DIR}/${file}
            -D VERSION=${biyos_VERSION}
            -D UTILS=${CMAKE_CURRENT_SOURCE_DIR}/utils
            -P ${CMAKE_CURRENT_SOURCE_DIR}/${file}.cmake)
    set_tests_properties(ProgramTest.${name} PROPERTIES
        ENVIRONMENT_MODIFICATION PATH=path_list_prepend:$<TARGET_FILE_DIR:biyos::biyos>)
endfunction()

add_run(Version version)
add_run(RoundTrip round_trip)
add_run(Fixed fixed)
add_run(Extension extension)
add_run(Missing missing)
add_run(Flag flag)
add_run(Json json)
add_run(Level level)
add_run(Check check)
add_run(Report solve/report)
add_run(Curve solve/curve)
add_run(Kinds solve/kinds)
add_run(Integer solve/integer)
add_run(Fit solve/fit)
add_run(Refused solve/refused)
add_run(Point solve/point)
add_run(Replay solve/replay)
add_run(Ampl ampl/solved)
add_run(AmplLimit ampl/limit)
add_run(AmplRefused ampl/refused)
add_run(AmplMissing ampl/missing)
if(UNIX)
    add_run(Interrupt solve/interrupt)
    add_run(AmplInterrupt ampl/interrupt)
endif()
