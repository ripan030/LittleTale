import QtQuick
import QtQuick.Layouts
import LittleTales.Backend

PageFrame {
    id: page
    property bool slow: false
    Timer {
        interval: 15000
        running: true
        onTriggered: page.slow = true
    }

    BouncingDots { Layout.alignment: Qt.AlignHCenter }
    StoryText {
        text: Story.busyMessage
        font.pixelSize: AppStyle.headingSize
    }
    StoryText {
        visible: page.slow && Story.canCancel
        text: "Still writing..."
        font.pixelSize: 19
    }
    // Not focused, so a repeated Enter cannot cancel
    BigButton {
        Layout.alignment: Qt.AlignHCenter
        visible: Story.canCancel
        quiet: true
        compact: true
        text: "Cancel"
        onClicked: Story.cancel()
    }
}
