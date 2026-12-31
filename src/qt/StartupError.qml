import QtQuick
import QtQuick.Controls

// Shown instead of the app when it cannot start
ApplicationWindow {
    property string message

    width: 640
    height: 400
    visible: true
    title: "LittleTales"
    color: AppStyle.background

    StoryText {
        anchors.fill: parent
        anchors.margins: 32
        verticalAlignment: Text.AlignVCenter
        text: "LittleTales could not start.\n\n" + message
    }
}
