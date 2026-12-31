# Runs `littletales --dummy`, reads one story through on stdin and checks it.
# Inputs: APP, CHOICE (A or B), WORK_DIR.
set(input_file "${WORK_DIR}/smoke_input_${CHOICE}.txt")
# Theme 1, two pages, the choice, two pages, The End, quit
file(WRITE "${input_file}" "1\n\n\n${CHOICE}\n\n\n\nq\n")

# The mock then keeps its stories in memory, away from any real library
unset(ENV{LITTLETALES_DB})
execute_process(
    COMMAND "${APP}" --dummy
    INPUT_FILE "${input_file}"
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    RESULT_VARIABLE result
    TIMEOUT 30)

if(NOT result EQUAL 0)
    message(FATAL_ERROR "Exit status ${result}\n${output}\n${errors}")
endif()

# Chapter 3 titles come from the mock provider's two branches
if(CHOICE STREQUAL "A")
    set(expected "Chapter 3: The Singing Frog")
else()
    set(expected "Chapter 3: The Wise Owl's Teacup")
endif()

# "My stories" shows that the finished story was kept for this run
foreach(text "Chapter 1: " "${expected}" "Chapter 4: " "=== The End ===" "My stories")
    string(FIND "${output}" "${text}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Missing '${text}' in output:\n${output}")
    endif()
endforeach()

# No colour codes when the output is not a terminal
string(ASCII 27 escape)
string(FIND "${output}" "${escape}" position)
if(NOT position EQUAL -1)
    message(FATAL_ERROR "Colour codes in piped output:\n${output}")
endif()
