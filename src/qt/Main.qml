import QtQuick
import QtQuick.Controls
import LittleTales.Backend

ApplicationWindow {
    width: 1100
    height: 720
    minimumWidth: 480
    minimumHeight: 400
    visible: true
    title: "LittleTales"
    color: AppStyle.background

    Binding { target: AppStyle; property: "night"; value: Story.night }
    Binding { target: AppStyle; property: "storySize"; value: Story.storySize }

    Backdrop { anchors.fill: parent }

    // Shows the page for the current screen, fading each new one in
    Loader {
        anchors.fill: parent
        focus: true
        enabled: !suggestion.visible  // Nor may the keyboard reach it
        onLoaded: appear.restart()
        NumberAnimation on opacity { id: appear; from: 0; to: 1; duration: 250 }
        source: ({
            profiles: "ProfilesPage.qml",
            home: "HomePage.qml",
            busy: "BusyPage.qml",
            page: "ReadingPage.qml",
            choices: "ChoicePage.qml",
            end: "EndPage.qml",
            problem: "ProblemPage.qml"
        })[Story.screen]
    }

    AvatarSuggestion {
        id: suggestion
        anchors.fill: parent
    }
}
