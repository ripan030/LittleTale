import QtQuick
import LittleTales

// A paragraph of a story being listened to, with one stretch of it highlighted.
// It looks as a paragraph of the reading page does.
Item {
    id: paragraph
    property alias text: words.text  // Rich text, as markSpeech makes it
    property int from: -1            // The highlighted characters; none if -1
    property int to: -1
    property color marker
    // The highlight, one rectangle for each line it covers
    property var marks: []
    signal placed(var marks)

    implicitHeight: words.contentHeight

    function place() {
        const found = []
        for (let at = from; from >= 0 && at < to && at < words.length; ++at) {
            const here = words.positionToRectangle(at)
            const next = words.positionToRectangle(at + 1)
            // The space a line breaks at has nothing after it on its line
            const right = next.y === here.y ? next.x : here.x
            const line = found.length ? found[found.length - 1] : null
            if (line && line.y === here.y) {
                line.right = Math.max(line.right, right)
            } else {
                found.push({ x: here.x, y: here.y, right: right, height: here.height })
            }
        }
        marks = found
        placed(found)
    }

    // After the text has been laid out again
    onFromChanged: Qt.callLater(place)
    onToChanged: Qt.callLater(place)
    onWidthChanged: Qt.callLater(place)
    Component.onCompleted: Qt.callLater(place)

    Repeater {
        model: paragraph.marks
        Rectangle {
            objectName: "spokenMark"
            x: modelData.x - 3
            y: modelData.y
            width: modelData.right - modelData.x + 6
            height: modelData.height
            radius: 6
            color: paragraph.marker
        }
    }
    TextEdit {
        id: words
        objectName: "listenParagraph"
        width: parent.width
        textFormat: TextEdit.RichText
        wrapMode: TextEdit.Wrap
        readOnly: true
        activeFocusOnPress: false
        activeFocusOnTab: false
        selectByMouse: false
        color: AppStyle.text
        font.pixelSize: AppStyle.storySize
        onContentHeightChanged: Qt.callLater(paragraph.place)
        onContentWidthChanged: Qt.callLater(paragraph.place)
        onTextChanged: Qt.callLater(paragraph.place)
    }
}
