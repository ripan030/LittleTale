import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A centred column that scrolls when it is taller than the window, above an
// optional row of buttons that always stays in view.
Item {
    id: frame
    default property alias content: column.data
    property alias footer: bar.data
    property alias header: top.data
    property int maxWidth: 720  // Of the scrolling column
    // Short content sits in the middle; otherwise it fills from the top
    property bool centred: true
    property alias spacing: column.spacing

    // The button the keyboard is on, to scroll it into view
    readonly property Item focused: Window.activeFocusItem
    onFocusedChanged: reveal(focused)

    function toTop() { scroller.contentY = 0 }

    function reveal(item) {
        for (let parent = item; parent; parent = parent.parent) {
            if (parent !== column) continue
            const top = item.mapToItem(scroller.contentItem, 0, 0).y
            if (top < scroller.contentY) {
                scroller.contentY = Math.max(0, top - 16)
            } else if (top + item.height > scroller.contentY + scroller.height) {
                scroller.contentY = top + item.height + 16 - scroller.height
            }
        }
    }

    Flickable {
        id: scroller
        anchors { left: parent.left; right: parent.right; top: top.bottom; bottom: bar.top }
        contentHeight: column.height + 32
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        // Stays on screen while there is more to see
        ScrollBar.vertical: ScrollBar {
            id: scrollBar
            objectName: "scrollBar"
            policy: scroller.contentHeight > scroller.height ? ScrollBar.AlwaysOn
                                                             : ScrollBar.AlwaysOff
            contentItem: Rectangle {
                implicitWidth: 12
                radius: 6
                color: AppStyle.accentHover
            }
        }

        ColumnLayout {
            id: column
            x: (scroller.width - width) / 2
            y: frame.centred ? Math.max(16, (scroller.height - height) / 2) : 16
            height: frame.centred ? implicitHeight
                                  : Math.max(implicitHeight, scroller.height - 32)
            width: Math.min(scroller.width - 64, frame.maxWidth)
            spacing: 20
        }
    }

    ColumnLayout {
        id: top
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            leftMargin: 16
            rightMargin: 16
            topMargin: visibleChildren.length > 0 ? 12 : 0
        }
    }

    ColumnLayout {
        id: bar
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            leftMargin: 16
            rightMargin: 16
            bottomMargin: visibleChildren.length > 0 ? 20 : 0
        }
    }
}
