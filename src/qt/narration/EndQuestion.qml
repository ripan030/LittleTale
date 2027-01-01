import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LittleTales
import LittleTales.Backend

// At the end of a story without audio: whether to make it, and in which tone.
// `parent.story` is the story.
ColumnLayout {
    id: question
    readonly property var story: parent.story
    readonly property var info: {
        Narration.revision  // Looked at again after each change
        return Narration.info(story)
    }
    // Only a story that had no audio on arrival is asked about, or told of it
    property bool asked: false
    Component.onCompleted: asked = info.state === "none"
    visible: asked
    spacing: 8

    StoryText {
        visible: question.info.state === "none"
        text: "Listen to this one later?"
        font.pixelSize: 19
    }
    RowLayout {
        visible: question.info.state === "none"
        Layout.alignment: Qt.AlignHCenter
        Layout.fillWidth: true
        Layout.maximumWidth: 470
        spacing: 10
        Repeater {
            model: Narration.tones
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 150
                spacing: 6
                BigButton {
                    objectName: "Tone " + modelData.id
                    readonly property bool last: Narration.lastTone === modelData.id
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    implicitWidth: 0
                    compact: true
                    quiet: !last
                    text: modelData.label
                    Accessible.description: modelData.description
                    onClicked: Narration.ask(question.story, modelData.id)
                }
                BigButton {
                    objectName: "Hear " + modelData.id
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: 100
                    compact: true
                    quiet: true
                    font.pixelSize: 17
                    text: "Hear"
                    icon.source: "qrc:/LittleTales/narration/icons/play.svg"
                    Accessible.name: "Hear " + modelData.label
                    onClicked: Narration.hear(modelData.id)
                }
            }
        }
    }

    StoryText {
        objectName: "audioNote"
        visible: question.info.state !== "none"
        font.pixelSize: 19
        text: {
            const state = question.info.state
            if (state === "ready") return "The " + question.info.tone + " audio is ready.\n"
                                          + "Play is in your library."
            if (state === "failed" || state === "downloadFailed") {
                return question.info.note + ".\nYou can try again from your library."
            }
            return "Making the " + question.info.tone + " audio.\n"
                   + "Play is in your library when it is ready."
        }
    }

    // The download question, over the whole window
    Popup {
        parent: Overlay.overlay
        width: parent ? parent.width : 0
        height: parent ? parent.height : 0
        padding: 0
        modal: true
        focus: true
        closePolicy: Popup.NoAutoClose
        background: null
        visible: Narration.askingDownload
        contentItem: Loader {
            focus: true
            active: Narration.askingDownload
            source: active ? "Dialogs.qml" : ""
        }
    }
}
