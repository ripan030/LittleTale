import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// What one story cost. Covers the page behind it, which the owner should disable.
Rectangle {
    id: dialog
    property string title
    property var usage  // As Story.storyUsage gives it
    property bool compact: false
    signal closed()

    color: "#99140e0a"
    // The focus is on Close, which passes the key up to here
    Keys.onEscapePressed: closed()

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onWheel: (wheel) => wheel.accepted = true
    }
    Rectangle {
        anchors.centerIn: parent
        width: Math.min(600, parent.width - 32)
        height: Math.min(column.implicitHeight + 32, parent.height - 16)
        radius: 24
        color: AppStyle.paper

        ColumnLayout {
            id: column
            anchors { fill: parent; margins: 16 }
            spacing: 8

            StoryText {
                text: dialog.title
                font.bold: true
                font.pixelSize: 22
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            // Scrolls if the window is too short for every row
            Flickable {
                id: scroller
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: rows.implicitHeight
                contentHeight: rows.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                ScrollBar.vertical: ScrollBar {
                    policy: scroller.contentHeight > scroller.height ? ScrollBar.AlwaysOn
                                                                     : ScrollBar.AlwaysOff
                }

                ColumnLayout {
                    id: rows
                    width: scroller.width - 12
                    spacing: 8
                    StoryText {
                        visible: dialog.usage.lines.length === 0
                        text: "Not recorded"
                        font.pixelSize: 19
                    }
                    UsageTable {
                        visible: dialog.usage.lines.length > 0
                        usage: dialog.usage
                        Layout.fillWidth: true
                    }
                    StoryText {
                        visible: dialog.usage.partly
                        text: "Partly recorded: some of this story was made before costs were kept."
                        font.pixelSize: 16
                    }
                    StoryText {
                        visible: dialog.usage.lines.length > 0
                        text: "Estimate at prices of " + dialog.usage.date
                        font.pixelSize: 14
                    }
                }
            }
            BigButton {
                Layout.alignment: Qt.AlignHCenter
                compact: true
                text: "Close"
                onClicked: dialog.closed()
                Keys.onUpPressed: scroller.contentY = Math.max(0, scroller.contentY - 60)
                Keys.onDownPressed: scroller.contentY = Math.max(0,
                    Math.min(scroller.contentHeight - scroller.height, scroller.contentY + 60))
                Component.onCompleted: forceActiveFocus(Qt.TabFocusReason)
            }
        }
    }
}
