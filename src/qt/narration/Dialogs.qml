import QtQuick
import QtQuick.Layouts
import LittleTales
import LittleTales.Backend

// The tone question and the download question, over the page behind them, which
// the owner should disable
Rectangle {
    id: dialog
    color: "#99140e0a"

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onWheel: (wheel) => wheel.accepted = true
    }
    Shortcut {
        sequence: "Escape"
        onActivated: Narration.askingDownload ? Narration.notNow() : Narration.cancel()
    }

    component Choice: BigButton {
        compact: true
        quiet: true
        font.pixelSize: 20
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(500, parent.width - 32)
        height: (Narration.askingDownload ? question.implicitHeight : tones.implicitHeight) + 40
        radius: 24
        color: AppStyle.paper

        ColumnLayout {
            id: tones
            visible: !Narration.askingDownload
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
            spacing: 8

            StoryText {
                text: "Choose how it sounds"
                font.bold: true
            }
            Repeater {
                model: Narration.tones
                RowLayout {
                    spacing: 8
                    Choice {
                        objectName: "Tone " + modelData.id
                        Layout.fillWidth: true
                        text: modelData.label
                              + (modelData.description ? " \u00B7 " + modelData.description : "")
                        onClicked: Narration.choose(modelData.id)
                        Component.onCompleted: if (index === 0) forceActiveFocus(Qt.TabFocusReason)
                    }
                    Choice {
                        objectName: "Hear " + modelData.id
                        implicitWidth: 110
                        text: "Hear"
                        icon.source: "qrc:/LittleTales/narration/icons/play.svg"
                        Accessible.name: "Hear " + modelData.label
                        onClicked: Narration.hear(modelData.id)
                    }
                }
            }
            Choice {
                Layout.alignment: Qt.AlignHCenter
                text: "Cancel"
                onClicked: Narration.cancel()
            }
        }

        ColumnLayout {
            id: question
            visible: Narration.askingDownload
            onVisibleChanged: if (visible) later.forceActiveFocus(Qt.TabFocusReason)
            Component.onCompleted: if (visible) later.forceActiveFocus(Qt.TabFocusReason)
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
            spacing: 8

            StoryText {
                text: "Download the voice?"
                font.bold: true
            }
            StoryText {
                text: "Reading stories aloud needs a one-time download of about 350 MB."
                font.pixelSize: 19
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 16
                BigButton {
                    id: later
                    compact: true
                    quiet: true
                    text: "Not now"
                    onClicked: Narration.notNow()
                }
                BigButton {
                    compact: true
                    text: "Download"
                    onClicked: Narration.download()
                }
            }
        }
    }
}
