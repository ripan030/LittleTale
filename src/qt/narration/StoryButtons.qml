import QtQuick
import QtQuick.Layouts
import LittleTales
import LittleTales.Backend

// Read and Play, under a story in the library. `parent.story` is the story.
ColumnLayout {
    id: buttons
    readonly property var story: parent.story
    readonly property bool finished: story.finished === true
    readonly property var info: {
        Narration.revision  // Looked at again after each change
        return finished ? Narration.info(story.id) : {}
    }
    spacing: 2

    RowLayout {
        spacing: 6
        BigButton {
            objectName: "Read " + buttons.story.title
            Layout.fillWidth: true
            Layout.preferredWidth: 100
            implicitWidth: 0
            compact: true
            quiet: true
            font.pixelSize: 18
            text: "Read"
            onClicked: Story.openStory(buttons.story.id)
        }
        BigButton {
            id: play
            readonly property bool ready: buttons.info.state === "ready"
            objectName: "Play " + buttons.story.title
            visible: buttons.finished
            Layout.fillWidth: true
            Layout.preferredWidth: 130
            implicitWidth: 0
            compact: true
            quiet: true
            font.pixelSize: 18
            ink: ready ? "#2b2440" : AppStyle.text
            text: buttons.info.label || ""
            icon.source: buttons.info.icon || ""
            enabled: buttons.info.enabled === true
            Accessible.description: buttons.info.note || ""
            onClicked: Narration.press(buttons.story.id, buttons.story.title, buttons.story.theme)
            background: Rectangle {
                radius: 24
                color: play.ready ? AppStyle.highlight : AppStyle.paper
                opacity: play.enabled ? 1 : 0.4
                border.width: play.visualFocus ? 5 : 2
                border.color: play.visualFocus ? AppStyle.highlight : AppStyle.line
            }
        }
    }
    StoryText {
        objectName: "Note " + buttons.story.title
        text: buttons.info.note || ""
        font.pixelSize: 15
        // Kept when empty, so the tiles line up
        Layout.preferredHeight: 22
    }
}
