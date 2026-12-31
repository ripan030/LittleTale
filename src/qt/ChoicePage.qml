import QtQuick
import QtQuick.Layouts
import LittleTales.Backend

// The parent asks, the child points. Picking only marks a card; "Continue
// story" sends the choice, which cannot be changed. Nothing has focus at first,
// so a repeated Enter cannot pick a path.
PageFrame {
    id: page
    maxWidth: 1040
    property string picked

    StoryText {
        text: "Ask your child"
        color: AppStyle.accent
        font.pixelSize: 20
        font.bold: true
    }
    StoryText {
        text: Story.question
        font.pixelSize: AppStyle.headingSize
        font.bold: true
    }
    GridLayout {
        Layout.fillWidth: true
        columns: width >= 560 ? 2 : 1
        columnSpacing: 24
        rowSpacing: 20

        Repeater {
            model: Story.choices
            ChoiceCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1  // Both cards get the same width
                text: modelData.label
                picture: modelData.picture
                picked: page.picked === modelData.id
                maxPictureHeight: page.height < 560 ? 80 : 1000
                onClicked: page.picked = modelData.id
            }
        }
    }

    footer: RowLayout {
        id: actions
        readonly property bool compact: page.height < 560
        spacing: 12
        Layout.fillWidth: true
        Layout.maximumWidth: 960
        Layout.alignment: Qt.AlignHCenter

        BigButton {
            quiet: true
            compact: actions.compact
            text: "Back"
            icon.source: "icons/back.svg"
            onClicked: Story.back()
        }
        BigButton {
            quiet: true
            compact: actions.compact
            text: "Home"
            icon.source: "icons/home.svg"
            onClicked: Story.goHome()
        }
        Item { Layout.fillWidth: true }
        BigButton {
            Layout.fillWidth: true
            Layout.maximumWidth: 280
            compact: actions.compact
            text: page.width < 560 ? "Continue" : "Continue story"
            icon.source: page.width < 560 ? "" : "icons/next.svg"
            iconAfter: true
            enabled: page.picked !== ""
            onClicked: Story.choose(page.picked)
        }
    }
}
