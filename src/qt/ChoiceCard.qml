import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One path: a picture for the child to point at, and its words
EnterButton {
    id: card
    property string picture
    property bool picked: false
    property real maxPictureHeight: 1000  // Lower in a short window

    padding: 6
    implicitWidth: 200
    implicitHeight: implicitContentHeight + 2 * padding
    Accessible.name: text

    contentItem: ColumnLayout {
        spacing: 8
        Image {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(width * 260 / 480, card.maxPictureHeight)
            fillMode: Image.PreserveAspectFit
            sourceSize: Qt.size(960, 520)
            source: "pictures/" + card.picture + ".svg"
        }
        StoryText {
            text: card.text
            wrapMode: Text.WordWrap
            font.bold: true
            Layout.margins: 10
        }
    }

    background: Rectangle {
        radius: 24
        color: AppStyle.paper
        border.width: card.picked || card.visualFocus ? 6 : 2
        border.color: card.visualFocus ? AppStyle.highlight
                      : card.picked ? AppStyle.accent : AppStyle.line
    }
}
