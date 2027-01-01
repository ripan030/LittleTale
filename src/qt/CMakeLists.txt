find_package(Qt6 6.4 REQUIRED COMPONENTS Quick QuickControls2)

# Runs Qt's code generators (moc and friends) during the build
qt_standard_project_setup()

# The C++ side of the UI, shared by the program and its tests
add_library(littletales_qt_view STATIC
    library_model.cpp library_model.h
    qt_story_view.cpp qt_story_view.h
    qt_avatar_view.cpp qt_avatar_view.h
    avatar_feature.cpp avatar_feature.h
)
target_include_directories(littletales_qt_view PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(littletales_qt_view
    PUBLIC littletales_ui littletales_avatar Qt6::Core Qt6::Gui Qt6::Quick)

# Narration's parts of the window, if it is built
set(narration_qml "")
set(narration_resources "")
if(LITTLETALES_NARRATION)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Multimedia)
    add_library(littletales_qt_narration STATIC
        narration/audio_player.cpp narration/audio_player.h
        narration/qt_narration_view.cpp narration/qt_narration_view.h
        narration/narration_feature.cpp narration/narration_feature.h
    )
    target_include_directories(littletales_qt_narration PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(littletales_qt_narration
        PUBLIC littletales_narration littletales_core Qt6::Core Qt6::Qml
        PRIVATE littletales_narration_sherpa Qt6::Multimedia)
    set(narration_qml narration/Dialogs.qml narration/EndQuestion.qml narration/ListeningPage.qml
        narration/SpokenParagraph.qml narration/SpokenText.qml
        narration/StoryButtons.qml)
    set(narration_resources
        narration/icons/clock.svg
        narration/icons/play.svg
        narration/icons/sound.svg
        narration/icons/speaker.svg
        narration/icons/warning.svg
        narration/sounds/bedtime.wav
        narration/sounds/cheerful.wav
        narration/sounds/warm.wav)
endif()

# The QML pages, compiled into a library that the program and its tests share
set_source_files_properties(AppStyle.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_library(littletales_qt_ui STATIC)
qt_add_qml_module(littletales_qt_ui
    URI LittleTales
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/LittleTales
    QML_FILES
        AppStyle.qml
        Backdrop.qml
        ConfirmDialog.qml
        AvatarSuggestion.qml
        PhotoControls.qml
        PhotoPicker.qml
        Portrait.qml
        FrameEditor.qml
        ProfileForm.qml
        ProfilesPage.qml
        SettingsPage.qml
        StoryCard.qml
        ThemeArt.qml
        ThemeForm.qml
        ThemeTile.qml
        BigButton.qml
        BouncingDots.qml
        BusyPage.qml
        ChoiceCard.qml
        ChoicePage.qml
        EndPage.qml
        HomePage.qml
        EnterButton.qml
        IconButton.qml
        LibraryPage.qml
        StoryTile.qml
        NewStoryPage.qml
        Main.qml
        NavBar.qml
        PageFrame.qml
        ProblemPage.qml
        ReadingPage.qml
        StartupError.qml
        StoryText.qml
        UsageDialog.qml
        UsageTable.qml
        ${narration_qml}
    RESOURCES
        ${narration_resources}
        fonts/Baloo2.ttf
        fonts/OFL.txt
        scenes/leaf.svg
        scenes/boat.svg
        scenes/balloon.svg
        scenes/song.svg
        scenes/gift.svg
        scenes/star.svg
        icons/back.svg
        icons/home.svg
        icons/moon.svg
        icons/next.svg
        icons/person.svg
        icons/plus.svg
        icons/settings.svg
        icons/more.svg
        icons/star-filled.svg
        icons/star.svg
        icons/trash.svg
        icons/info.svg
        icons/retry.svg
        icons/sun.svg
        pictures/ball.svg
        pictures/balloon.svg
        pictures/basket.svg
        pictures/bell.svg
        pictures/blanket.svg
        pictures/boat.svg
        pictures/box.svg
        pictures/bridge.svg
        pictures/call.svg
        pictures/drum.svg
        pictures/flower.svg
        pictures/food.svg
        pictures/fruit.svg
        pictures/gift.svg
        pictures/hat.svg
        pictures/heart.svg
        pictures/kite.svg
        pictures/ladder.svg
        pictures/lamp.svg
        pictures/leaf.svg
        pictures/look.svg
        pictures/map.svg
        pictures/net.svg
        pictures/rope.svg
        pictures/seed.svg
        pictures/shovel.svg
        pictures/song.svg
        pictures/star.svg
        pictures/stick.svg
        pictures/stone.svg
        pictures/wait.svg
        pictures/water.svg
)
target_link_libraries(littletales_qt_ui PUBLIC Qt6::Quick Qt6::QuickControls2)

qt_add_executable(littletales_qt main_qt.cpp qt_task_runner.h)
target_link_libraries(littletales_qt
    PRIVATE
        littletales_app
        littletales_qt_view
        littletales_qt_uiplugin
        littletales_qt_ui
)

target_compile_definitions(littletales_qt PRIVATE LITTLETALES_VERSION="${PROJECT_VERSION}")
if(LITTLETALES_NARRATION)
    target_link_libraries(littletales_qt PRIVATE littletales_qt_narration)
    target_compile_definitions(littletales_qt PRIVATE LITTLETALES_NARRATION)
endif()

# Next to the console program
set_target_properties(littletales_qt PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR})

if(BUILD_TESTING)
    # Loads the window without a display, then exits
    add_test(NAME qt_window_loads COMMAND littletales_qt --dummy --check)
    set_tests_properties(qt_window_loads PROPERTIES
        # An empty LITTLETALES_DB keeps the test away from any real library
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LITTLETALES_DB="
        TIMEOUT 30)

    # Clicks through the same compiled QML pages as the program
    add_executable(qt_ui_tests ${PROJECT_SOURCE_DIR}/tests/qt_ui_test.cpp)
    target_link_libraries(qt_ui_tests
        PRIVATE
            littletales_app
            littletales_qt_view
            littletales_qt_uiplugin
        littletales_qt_ui
            GTest::gtest
    )
    gtest_discover_tests(qt_ui_tests PROPERTIES TIMEOUT 30)

    # The avatar feature's Qt side
    add_executable(avatar_qt_tests
        ${PROJECT_SOURCE_DIR}/tests/avatar/qt_avatar_test.cpp
        ${PROJECT_SOURCE_DIR}/tests/avatar/avatar_ui_test.cpp)
    target_include_directories(avatar_qt_tests PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(avatar_qt_tests
        PRIVATE littletales_app littletales_qt_view littletales_qt_uiplugin littletales_qt_ui
                GTest::gtest)
    gtest_discover_tests(avatar_qt_tests PROPERTIES TIMEOUT 30)

    # Narration's screens, over a fake voice
    if(LITTLETALES_NARRATION)
        add_executable(narration_ui_tests ${PROJECT_SOURCE_DIR}/tests/narration/narration_ui_test.cpp)
        # Away from the module's files on disk, which the program does not have
        # beside it: the screens must load from what is built in, as they do there
        set_target_properties(narration_ui_tests PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/narration_ui)
        target_include_directories(narration_ui_tests PRIVATE ${PROJECT_SOURCE_DIR}/tests)
        target_compile_definitions(narration_ui_tests
            PRIVATE PROJECT_ROOT_DIR="${PROJECT_SOURCE_DIR}")
        target_link_libraries(narration_ui_tests
            PRIVATE littletales_app littletales_qt_view littletales_qt_narration
                    littletales_qt_uiplugin littletales_qt_ui Qt6::Multimedia GTest::gtest)
        gtest_discover_tests(narration_ui_tests PROPERTIES TIMEOUT 60)
    endif()
endif()
