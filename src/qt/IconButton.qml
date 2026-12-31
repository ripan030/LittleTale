import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl  // IconImage, which tints an icon

// A small button that shows only its icon. `text` names it for screen readers.
EnterButton {
    id: button
    property color tint: AppStyle.text

    implicitWidth: 44
    implicitHeight: 44
    padding: 10
    Accessible.name: text

    contentItem: IconImage {
        source: button.icon.source
        sourceSize: Qt.size(48, 48)
        color: button.tint
    }
    background: Rectangle {
        radius: width / 2
        color: button.down || button.hovered ? AppStyle.background : "transparent"
        border.width: button.visualFocus ? 3 : 0
        border.color: AppStyle.highlight
    }
}
