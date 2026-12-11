include(${UTILS}/run.cmake)
include(${UTILS}/models.cmake)

file(WRITE "${WORK}/curve.bys" "${curve_bys}")
run(0 convert curve.bys curve.nl)

set(ENV{biyos_options} "compltol_abs=0 maxiter=2000000000 maxtime=30")
set(driver [=[
"$1" curve -AMPL >out.txt 2>err.txt &
pid=$!
tries=0
until grep -q "compltol_abs at zero" err.txt; do
    tries=$((tries + 1))
    if [ "$tries" -gt 2000 ] || ! kill -0 "$pid" 2>/dev/null; then
        kill -KILL "$pid" 2>/dev/null
        echo "the solve did not start"
        exit 1
    fi
    sleep 0.01
done
kill -INT "$pid"
wait "$pid"
]=])

execute_process(
    COMMAND sh -c "${driver}" sh "${PROGRAM}"
    WORKING_DIRECTORY "${WORK}"
    TIMEOUT 60
    RESULT_VARIABLE result
    OUTPUT_VARIABLE driven)
file(READ "${WORK}/out.txt" out)
file(READ "${WORK}/err.txt" err)
if(NOT result STREQUAL "0")
    message(FATAL_ERROR "the interrupted solve ended ${result}\n${driven}${out}${err}")
endif()
expect_match("${out}" "^biyos ${VERSION}: user stop; ")
file(STRINGS "${WORK}/curve.sol" lines)
list(GET lines -1 objno)
expect_match("${objno}" "^objno 0 404$")
