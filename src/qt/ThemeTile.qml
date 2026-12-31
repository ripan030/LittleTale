import QtQuick
import QtQuick.Layouts

// A big button with the theme's picture above its name
BigButton {
    id: tile
    property string theme

    implicitHeight: 230
    implicitWidth: 260
    topPadding: 14
    bottomPadding: 14

    contentItem: ColumnLayout {
        spacing: 10

        ThemeArt {
            Layout.fillWidth: true
            Layout.fillHeight: true
            theme: tile.theme
        }
        StoryText {
            text: tile.text
            font: tile.font
            color: AppStyle.accentText
            wrapMode: Text.WordWrap
        }
    }
}
