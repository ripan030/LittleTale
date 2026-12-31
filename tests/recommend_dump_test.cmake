# Makes a library with `littletales --dummy`, then dumps it.
# Inputs: APP, TOOL, WORK_DIR.
set(library "${WORK_DIR}/recommend_dump_test.db")
file(REMOVE "${library}" "${library}-wal" "${library}-shm")
set(input_file "${WORK_DIR}/recommend_dump_input.txt")
file(WRITE "${input_file}" "1\n\n\nA\n\n\n\nq\n")

set(ENV{LITTLETALES_DB} "${library}")
execute_process(COMMAND "${APP}" --dummy INPUT_FILE "${input_file}"
    OUTPUT_QUIET RESULT_VARIABLE made TIMEOUT 30)
if(NOT made EQUAL 0)
    message(FATAL_ERROR "No library: exit status ${made}")
endif()
file(SHA256 "${library}" before)

execute_process(COMMAND "${TOOL}" "${library}" Tanaya 7
    OUTPUT_VARIABLE output ERROR_VARIABLE errors RESULT_VARIABLE result TIMEOUT 30)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Exit status ${result}\n${output}\n${errors}")
endif()
foreach(text "1 stories, 0 with a label" "== Matrix" "finding" "squirrel"
             "== Per tag" "model weight" "Model bias 0.00" "Scorer in use" "== Next recommended combo" "Pick: " "Card: " "(seed 7)"
             "counting (in use by the app)" "\nlogistic\n" "\nblend\n")
    string(FIND "${output}" "${text}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Missing '${text}' in output:\n${output}")
    endif()
endforeach()

file(SHA256 "${library}" after)
if(NOT before STREQUAL after)
    message(FATAL_ERROR "The library was changed")
endif()

execute_process(COMMAND "${TOOL}" "${library}" Nobody
    OUTPUT_QUIET ERROR_VARIABLE errors RESULT_VARIABLE result TIMEOUT 30)
if(result EQUAL 0 OR NOT errors MATCHES "There are: Tanaya")
    message(FATAL_ERROR "An unknown name was not reported: ${result} ${errors}")
endif()
