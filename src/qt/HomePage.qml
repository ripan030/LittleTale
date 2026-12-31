import QtQuick

// The library and, behind "New story" and the gear, the themes and Settings. Which of these is showing is
// only layout, so it is kept here: to the presenter both are Home.
Item {
    id: home
    property string section: "library"  // or "themes"

    Loader {
        id: pages
        anchors.fill: parent
        focus: true
        source: home.section === "themes" ? "NewStoryPage.qml"
                : home.section === "settings" ? "SettingsPage.qml" : "LibraryPage.qml"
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
