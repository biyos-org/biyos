include(${UTILS}/run.cmake)
include(${UTILS}/models.cmake)

file(WRITE "${WORK}/curve.bys" "${curve_bys}")

set(driver [=[
"$1" solve curve.bys compltol_abs=0 maxiter=2000000000 maxtime=30 >out.txt 2>err.txt &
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
expect_match("${out}" "^termination stop\n")
