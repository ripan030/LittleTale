import QtQuick
import QtQuick.Layouts

// Asks before something that cannot be undone. Covers the page behind it, which
// the owner should disable. Keeping has the focus.
Rectangle {
    id: dialog
    property string title
    property string message
    property bool compact: false
    property string keepText: "Keep it"
    // For what is easily made again: Delete is the filled button. Keep still has
    // the focus.
    property bool easyToRedo: false
    signal kept()
    signal confirmed()

    color: "#99140e0a"

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onWheel: (wheel) => wheel.accepted = true
    }
    Rectangle {
        anchors.centerIn: parent
        width: Math.min(460, parent.width - 32)
        height: question.implicitHeight + 40
        radius: 24
        color: AppStyle.paper

        ColumnLayout {
            id: question
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
            spacing: 8

            StoryText {
                text: dialog.title
                font.bold: true
            }
            StoryText {
                text: dialog.message
                font.pixelSize: 19
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 16
                BigButton {
                    compact: dialog.compact
                    quiet: dialog.easyToRedo
                    text: dialog.keepText
                    onClicked: dialog.kept()
                    Component.onCompleted: forceActiveFocus(Qt.TabFocusReason)
                }
                BigButton {
                    objectName: "Confirm delete"
                    quiet: !dialog.easyToRedo
                    compact: dialog.compact
                    text: "Delete"
                    onClicked: dialog.confirmed()
                }
            }
        }
    }
}
