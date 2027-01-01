import QtQuick
import QtQuick.Layouts
import LittleTales.Backend

PageFrame {
    StoryText {
        text: "The End"
        font.pixelSize: AppStyle.endSize
        font.bold: true
    }
    StoryText { text: Story.storyTitle }
    // Optional: the parent asks, and taps what the child says
    StoryText {
        text: "What did you both think?"
        font.pixelSize: 19
    }
    // One centred row, which narrows with the window
    RowLayout {
        Layout.alignment: Qt.AlignHCenter
        Layout.fillWidth: true
        Layout.maximumWidth: 470
        spacing: 10
        Repeater {
            model: [{ value: "loved", label: "Loved it" }, { value: "ok", label: "It was OK" },
                    { value: "no", label: "Not really" }]
            BigButton {
                readonly property bool chosen: Story.rating === modelData.value
                Layout.fillWidth: true
                Layout.preferredWidth: 150
                Layout.minimumWidth: 0
                Layout.fillHeight: true  // As tall as one whose words wrap
                leftPadding: 6
                rightPadding: 6
                compact: true
                quiet: !chosen
                text: modelData.label
                Accessible.checkable: true
                Accessible.checked: chosen
                onClicked: Story.rateStory(Story.storyId, modelData.value)
            }
        }
    }
    // "Listen to this one later?", where narration is part of the app
    Loader {
        readonly property var story: Story.storyId
        Layout.fillWidth: true
        active: typeof Narration !== "undefined"
        visible: active && item !== null && item.asked
        source: active ? "narration/EndQuestion.qml" : ""
    }
    BigButton {
        Layout.alignment: Qt.AlignHCenter
        text: "Home"
        icon.source: "icons/home.svg"
        onClicked: Story.goHome()
        Component.onCompleted: forceActiveFocus(Qt.TabFocusReason)
    }
}
