import QtQuick
import QtQuick.Layouts
import LittleTales.Backend

// The buttons under a story
RowLayout {
    property bool showPrevious: true
    property alias nextButton: next

    readonly property bool compact: Window.height < 560

    spacing: 12
    Layout.fillWidth: true
    Layout.maximumWidth: 960
    Layout.alignment: Qt.AlignHCenter

    BigButton {
        quiet: true
        compact: parent.compact
        text: "Back"
        icon.source: "icons/back.svg"
        enabled: showPrevious
        onClicked: Story.back()
    }
    Item { Layout.fillWidth: true }
    BigButton {
        id: next
        compact: parent.compact
        Layout.preferredWidth: 280
        Layout.fillWidth: true
        Layout.maximumWidth: 280
        text: "Next page"
        icon.source: "icons/next.svg"
        iconAfter: true
        onClicked: Story.next()
    }
}
