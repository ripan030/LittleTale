import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LittleTales

// The sheet of paper of the listening screen. Only its words scroll, and they
// follow the sentence being spoken.
Rectangle {
    id: sheet
    default property alias content: column.data
    property bool follows: true  // Not while paused
    readonly property bool gliding: glide.running
    // Where the spoken sentence is among the words; empty if none
    property rect spoken

    radius: 24
    color: AppStyle.paper
    border { width: 2; color: AppStyle.paperEdge }

    function toTop() {
        glide.stop()
        byHand.stop()
        spoken = Qt.rect(0, 0, 0, 0)
        words.contentY = 0
    }

    // Called by a paragraph with the marks of its highlight
    function show(paragraph, marks) {
        if (marks.length === 0) return
        const first = marks[0], last = marks[marks.length - 1]
        const top = paragraph.mapToItem(words.contentItem, 0, first.y).y
        spoken = Qt.rect(0, top, 1, last.y + last.height - first.y)
        follow()
    }

    // Leaves a sentence that can be seen where it is. Otherwise starts it a
    // third of the way down, higher if that would cut its end off, and never
    // above its first line.
    function follow() {
        if (!follows || byHand.running || words.moving || spoken.height <= 0) return
        const top = spoken.y, bottom = spoken.y + spoken.height
        if (top >= words.contentY && bottom <= words.contentY + words.height) return
        const wanted = Math.min(top, Math.max(top - words.height / 3, bottom - words.height))
        const end = Math.max(0, words.contentHeight - words.height)
        glide.stop()
        glide.to = Math.max(0, Math.min(wanted, end))
        glide.start()
    }

    function scrolledByHand() {
        glide.stop()
        byHand.restart()
    }

    onFollowsChanged: follow()
    onHeightChanged: Qt.callLater(follow)

    Timer {
        id: byHand
        interval: 5000
        onTriggered: sheet.follow()
    }
    NumberAnimation {
        id: glide
        target: words
        property: "contentY"
        duration: 400
        easing.type: Easing.InOutQuad
    }

    Flickable {
        id: words
        objectName: "spokenScroller"
        anchors { fill: parent; topMargin: 12; bottomMargin: 12; leftMargin: 24; rightMargin: 24 }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        contentHeight: column.height + 24
        // Dragging, flicking and the wheel; not the gliding
        onMovementStarted: sheet.scrolledByHand()
        onMovementEnded: sheet.scrolledByHand()

        ScrollBar.vertical: ScrollBar {
            policy: words.contentHeight > words.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            onPressedChanged: sheet.scrolledByHand()
            contentItem: Rectangle {
                implicitWidth: 8
                radius: 4
                color: AppStyle.accentHover
            }
        }

        ColumnLayout {
            id: column
            width: words.width - 8
            // Short text sits in the middle
            y: Math.max(12, (words.height - height) / 2)
            spacing: 20
        }
    }
}
