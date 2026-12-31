import QtQuick
import QtQuick.Layouts
import LittleTales.Backend

PageFrame {
    StoryText {
        text: Story.problemMessage
        font.pixelSize: AppStyle.headingSize
    }
    BigButton {
        Layout.alignment: Qt.AlignHCenter
        text: "Try again"
        icon.source: "icons/retry.svg"
        visible: Story.canRetry
        onClicked: Story.retry()
        Component.onCompleted: if (visible) forceActiveFocus(Qt.TabFocusReason)
    }
    BigButton {
        Layout.alignment: Qt.AlignHCenter
        text: "Home"
        icon.source: "icons/home.svg"
        onClicked: Story.goHome()
        Component.onCompleted: if (!Story.canRetry) forceActiveFocus(Qt.TabFocusReason)
    }
}
