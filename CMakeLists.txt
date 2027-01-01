cmake_minimum_required(VERSION 3.16)
project(LittleTales VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)

# Without a build type the compiler optimises nothing
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Debug, Release or RelWithDebInfo" FORCE)
endif()

find_package(CURL REQUIRED)
find_package(SQLite3 REQUIRED)
# The avatar feature reads and writes pictures with OpenCV and runs its models
# with ONNX Runtime, the prebuilt one in third_party/. Its version is the one
# sherpa-onnx, which narration uses, was built against.
set(onnxruntime_version 1.28.2)
set(sherpa_onnx_version 1.13.8)
find_package(OpenCV REQUIRED COMPONENTS core imgcodecs imgproc)
set(default_onnxruntime "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime")
set(ONNXRUNTIME_ROOT "${default_onnxruntime}" CACHE PATH "Where ONNX Runtime is unpacked")
# Fetched while configuring, as the libraries below need it from the start. A
# copy of your own, named by ONNXRUNTIME_ROOT, is left alone.
if(ONNXRUNTIME_ROOT STREQUAL default_onnxruntime
        AND NOT EXISTS "${ONNXRUNTIME_ROOT}/lib/libonnxruntime.so.${onnxruntime_version}")
    message(STATUS "Fetching ONNX Runtime into third_party/")
    execute_process(COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/tools/fetch_onnxruntime.sh"
        RESULT_VARIABLE fetched)
    if(NOT fetched EQUAL 0)
        message(FATAL_ERROR "ONNX Runtime could not be fetched.")
    endif()
endif()
find_library(ONNXRUNTIME_LIBRARY onnxruntime PATHS "${ONNXRUNTIME_ROOT}/lib" NO_DEFAULT_PATH)
if(NOT ONNXRUNTIME_LIBRARY)
    message(FATAL_ERROR "No ONNX Runtime in ${ONNXRUNTIME_ROOT}/lib")
endif()
add_library(onnxruntime SHARED IMPORTED)
set_target_properties(onnxruntime PROPERTIES
    IMPORTED_LOCATION "${ONNXRUNTIME_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${ONNXRUNTIME_ROOT}/include")

# Reading stories aloud. Off, nothing of it is built or fetched.
option(LITTLETALES_NARRATION "Build story narration" ON)
if(LITTLETALES_NARRATION)
    # sherpa-onnx turns text into speech. It runs on the ONNX Runtime above.
    set(sherpa_onnx_root "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sherpa-onnx")
    set(sherpa_onnx_fetched "")
    if(EXISTS "${sherpa_onnx_root}/VERSION")
        file(STRINGS "${sherpa_onnx_root}/VERSION" sherpa_onnx_fetched)
    endif()
    if(NOT sherpa_onnx_fetched STREQUAL sherpa_onnx_version)
        message(STATUS "Fetching sherpa-onnx into third_party/")
        execute_process(COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/tools/fetch_sherpa_onnx.sh"
            RESULT_VARIABLE fetched)
        if(NOT fetched EQUAL 0)
            message(FATAL_ERROR "sherpa-onnx could not be fetched.")
        endif()
    endif()
    # It looks for ONNX Runtime beside itself, under this name
    file(CREATE_LINK "${ONNXRUNTIME_LIBRARY}" "${sherpa_onnx_root}/lib/libonnxruntime.so" SYMBOLIC)
    add_library(sherpa_onnx SHARED IMPORTED)
    set_target_properties(sherpa_onnx PROPERTIES
        IMPORTED_LOCATION "${sherpa_onnx_root}/lib/libsherpa-onnx-c-api.so"
        INTERFACE_INCLUDE_DIRECTORIES "${sherpa_onnx_root}/include"
        INTERFACE_LINK_LIBRARIES onnxruntime)
endif()

include(FetchContent)

FetchContent_Declare(
    json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
  nlohmann_json_schema_validator
  GIT_REPOSITORY https://github.com/pboettch/json-schema-validator.git
  GIT_TAG 2.4.1
  GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(json nlohmann_json_schema_validator)

# What to suggest next. It uses nothing of the rest of the app.
add_library(littletales_recommend
    src/recommend/blend_scorer.cpp
    src/recommend/config.cpp
    src/recommend/count_scorer.cpp
    src/recommend/label.cpp
    src/recommend/logistic_scorer.cpp
    src/recommend/recommender.cpp
    src/recommend/wording.cpp
)
target_include_directories(littletales_recommend PUBLIC src)
target_link_libraries(littletales_recommend PRIVATE nlohmann_json::nlohmann_json)

# Photos and avatars. It uses nothing of the rest of the app.
add_library(littletales_avatar
    src/avatar/anime_style.cpp
    src/avatar/avatar_service.cpp
    src/avatar/curl_model_downloader.cpp
    src/avatar/drawn_style.cpp
    src/avatar/file_avatar_store.cpp
    src/avatar/ghibli_style.cpp
    src/avatar/jp_face_style.cpp
    src/avatar/model_run.cpp
    src/avatar/toon_style.cpp
)
target_include_directories(littletales_avatar PUBLIC src)
target_link_libraries(littletales_avatar PRIVATE
    CURL::libcurl nlohmann_json::nlohmann_json ${OpenCV_LIBS} onnxruntime)

# Narration uses nothing of the rest of the app
if(LITTLETALES_NARRATION)
    find_package(Threads REQUIRED)
    add_library(littletales_narration
        src/narration/config.cpp
        src/narration/sentences.cpp
        src/narration/service.cpp
        src/narration/store.cpp
        src/narration/voice_model.cpp
        src/narration/worker.cpp
    )
    target_include_directories(littletales_narration PUBLIC src)
    target_link_libraries(littletales_narration
        PRIVATE CURL::libcurl nlohmann_json::nlohmann_json PUBLIC Threads::Threads)

    # The one part of it that needs sherpa-onnx
    add_library(littletales_narration_sherpa src/narration/sherpa/sherpa_engine.cpp)
    target_link_libraries(littletales_narration_sherpa
        PUBLIC littletales_narration PRIVATE sherpa_onnx)
endif()

add_library(littletales_core
    src/prompt/prompt_builder.cpp
    src/llm/llm_provider_factory.cpp
    src/llm/gemini_provider.cpp
    src/llm/fallback_llm_provider.cpp
    src/config/story_config.cpp
    src/profile/profile_validator.cpp
    src/profile/profile_loader.cpp
    src/validation/story_validator.cpp
    src/llm/story_schemas.cpp
    src/repository/database.cpp
    src/repository/sqlite_story_repo.cpp
    src/story/story_manager.cpp
    src/theme/theme_catalog.cpp
    src/llm/http_post.cpp
    src/scoring/story_scoring.cpp
    src/scoring/scoring_config.cpp
    src/scoring/story_judge.cpp
)

target_include_directories(littletales_core PUBLIC src)

target_link_libraries(littletales_core
    PUBLIC
        littletales_recommend
        CURL::libcurl
        nlohmann_json::nlohmann_json
    PRIVATE
        nlohmann_json_schema_validator::validator
        SQLite::SQLite3
)

target_compile_definitions(littletales_core
    PUBLIC
        PROJECT_ROOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)

# Builds the objects behind the UI, shared by every front end
add_library(littletales_app src/app/app_context.cpp)
target_link_libraries(littletales_app PUBLIC littletales_core)

# Screen flow, shared by every front end
add_library(littletales_ui src/ui/story_presenter.cpp)
target_link_libraries(littletales_ui PUBLIC littletales_core)

add_library(littletales_console src/console/console_view.cpp)
target_link_libraries(littletales_console PUBLIC littletales_ui)

add_executable(littletales src/main.cpp)
target_link_libraries(littletales PRIVATE littletales_app littletales_console)

# Trial of story scoring: judges saved stories and prints statistics
add_library(littletales_trial tools/trial_scoring.cpp)
target_include_directories(littletales_trial PUBLIC tools)
target_link_libraries(littletales_trial PUBLIC littletales_core)

add_executable(score_trial tools/score_trial.cpp)
target_link_libraries(score_trial PRIVATE littletales_app littletales_trial SQLite::SQLite3)

# Prints the recommender's matrix, tag scores and next idea for one child
add_executable(recommend_dump tools/recommend_dump.cpp)
target_link_libraries(recommend_dump PRIVATE littletales_app SQLite::SQLite3)

# ------------------------------------------------------------------------------
# Unit Testing & CTest Integration
# ------------------------------------------------------------------------------
option(BUILD_TESTING "Build unit tests" ON)

if(BUILD_TESTING)
    enable_testing()

    find_package(GTest REQUIRED)
    include(GoogleTest)

    add_executable(prompt_builder_tests tests/prompt_builder_test.cpp)

    target_link_libraries(prompt_builder_tests
        PRIVATE
            littletales_core
            GTest::gtest_main
    )

    gtest_discover_tests(prompt_builder_tests)

    add_executable(story_tests
        tests/repository_test.cpp
        tests/sqlite_story_repo_test.cpp
        tests/mock_flow_test.cpp
        tests/fallback_provider_test.cpp
        tests/logging_provider_test.cpp
        tests/validator_test.cpp
        tests/story_manager_test.cpp
        tests/profile_validator_test.cpp
        tests/story_presenter_test.cpp
        tests/console_view_test.cpp
        tests/app_context_test.cpp
        tests/cancel_test.cpp
        tests/http_post_test.cpp
        tests/story_scoring_test.cpp
        tests/scoring_config_test.cpp
        tests/scoring_loop_test.cpp
        tests/recommender_schema_test.cpp
        tests/recommendation_input_test.cpp
    )

    target_link_libraries(story_tests
        PRIVATE
            littletales_app
            littletales_console
            littletales_trial
            GTest::gtest_main
    )

    gtest_discover_tests(story_tests)

    if(LITTLETALES_NARRATION)
        # That the two libraries load together, on one ONNX Runtime
        add_executable(narration_link_tests tests/narration/sherpa_link_test.cpp)
        target_link_libraries(narration_link_tests PRIVATE sherpa_onnx GTest::gtest_main)
        gtest_discover_tests(narration_link_tests)

        # Links narration alone, to show that it stands by itself
        add_executable(narration_tests
            tests/narration/config_test.cpp
            tests/narration/sentences_test.cpp
            tests/narration/service_test.cpp
            tests/narration/store_test.cpp
            tests/narration/voice_model_test.cpp
        )
        target_link_libraries(narration_tests PRIVATE littletales_narration GTest::gtest_main)
        target_compile_definitions(narration_tests
            PRIVATE PROJECT_ROOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
        gtest_discover_tests(narration_tests PROPERTIES TIMEOUT 60)

        # Most need the downloaded voice, named by LITTLETALES_TTS_MODEL
        add_executable(narration_engine_tests tests/narration/engine_test.cpp)
        target_link_libraries(narration_engine_tests
            PRIVATE littletales_narration_sherpa GTest::gtest_main)
        gtest_discover_tests(narration_engine_tests PROPERTIES TIMEOUT 300)
    endif()

    # Links the avatar feature alone, to show that it stands by itself
    add_executable(avatar_tests
        tests/avatar/store_test.cpp
        tests/avatar/service_test.cpp
        tests/avatar/downloader_test.cpp
        tests/avatar/anime_style_test.cpp
    )
    target_include_directories(avatar_tests PRIVATE tests)
    target_link_libraries(avatar_tests PRIVATE
        littletales_avatar ${OpenCV_LIBS} CURL::libcurl GTest::gtest_main)
    gtest_discover_tests(avatar_tests)

    # Links the recommender alone, to show that it stands by itself
    add_executable(recommender_tests tests/recommender_test.cpp)
    target_link_libraries(recommender_tests PRIVATE littletales_recommend GTest::gtest_main)
    target_compile_definitions(recommender_tests
        PRIVATE PROJECT_ROOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    gtest_discover_tests(recommender_tests)

    add_test(NAME recommend_dump_reads_a_library
        COMMAND ${CMAKE_COMMAND}
            -DAPP=$<TARGET_FILE:littletales>
            -DTOOL=$<TARGET_FILE:recommend_dump>
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/recommend_dump_test.cmake)

    # Run the real program with the mock provider, once per story branch
    foreach(choice A B)
        add_test(NAME app_smoke_choice_${choice}
            COMMAND ${CMAKE_COMMAND}
                -DAPP=$<TARGET_FILE:littletales>
                -DCHOICE=${choice}
                -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke_test.cmake)
    endforeach()
endif()

# The Qt window is optional, so the console build does not need Qt. It comes
# last so that testing is already enabled.
option(LITTLETALES_QT "Build the Qt front end" OFF)
if(LITTLETALES_QT)
    add_subdirectory(src/qt)
endif()
