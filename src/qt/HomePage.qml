import QtQuick
import LittleTales.Backend

// The library and, behind "New story" and the gear, the themes and Settings. Which of these is showing is
// only layout, so it is kept here: to the presenter both are Home.
Item {
    id: home
    property string section: "library"  // or "themes"

    Loader {
        id: pages
        anchors.fill: parent
        focus: true
        enabled: !narration.active  // Nor may the keyboard reach it
        source: typeof Narration !== "undefined" && Narration.listening !== 0
                ? "narration/ListeningPage.qml"
                : home.section === "themes" ? "NewStoryPage.qml"
                : home.section === "settings" ? "SettingsPage.qml" : "LibraryPage.qml"
    }
    // Its questions, where narration is part of the app
    Loader {
        id: narration
        anchors.fill: parent
        active: typeof Narration !== "undefined"
                && (Narration.choosing !== 0 || Narration.askingDownload)
        source: active ? "narration/Dialogs.qml" : ""
    }
    // Both pages ask to move with `open`
    Connections {
        target: pages.item
        function onOpen(section) { home.section = section }
    }
    Shortcut {
        sequence: "Escape"
        // A page handles Escape itself while a form or question is open
        enabled: home.section !== "library" && pages.item !== null && !pages.item.modal
        onActivated: home.section = "library"
    }
}
