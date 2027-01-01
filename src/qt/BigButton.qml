import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl  // IconImage, which tints an icon

EnterButton {
    id: button
    // A lesser action: outlined, so the main button stands out
    property bool quiet: false
    property bool compact: false  // For short windows
    property bool iconAfter: false  // For buttons that lead onwards
    // The colour of the words and icon
    property color ink: quiet ? AppStyle.text : AppStyle.accentText
    font.pixelSize: AppStyle.textSize
    padding: compact ? 8 : 20
    leftPadding: 12
    rightPadding: 12
    implicitHeight: Math.max(compact ? 52 : 80, implicitContentHeight + 2 * padding)
    implicitWidth: Math.max(150, implicitContentWidth + leftPadding + rightPadding)

    // Shrinks a little while pressed, so a tap is easy to see
    scale: down ? 0.96 : 1
    Behavior on scale { NumberAnimation { duration: 80 } }

    // The icon, if any, and the words, centred together
    contentItem: Item {
        readonly property bool hasIcon: button.icon.source.toString() !== ""
        readonly property real gap: hasIcon ? glyph.width + 8 : 0
        implicitWidth: gap + label.implicitWidth
        implicitHeight: Math.max(label.implicitHeight, glyph.height)
        opacity: button.enabled ? 1 : 0.5

        IconImage {
            id: glyph
            visible: parent.hasIcon
            x: button.iconAfter ? label.x + label.width + 8 : label.x - width - 8
            anchors.verticalCenter: parent.verticalCenter
            width: parent.hasIcon ? AppStyle.textSize : 0
            height: width
            sourceSize: Qt.size(48, 48)
            source: button.icon.source
            color: label.color
        }
        StoryText {
            id: label
            objectName: "label"
            x: (button.iconAfter ? 0 : parent.gap) + (parent.width - parent.gap - width) / 2
            width: Math.min(Math.ceil(implicitWidth), parent.width - parent.gap)
            height: parent.height
            text: button.text
            font: button.font
            color: button.ink
            wrapMode: Text.WordWrap  // Never splits a word
            verticalAlignment: Text.AlignVCenter
        }
    }

    background: Rectangle {
        radius: 24
        color: button.quiet ? (button.down || button.hovered ? AppStyle.background : AppStyle.paper)
               : button.down ? AppStyle.accentDown
               : button.hovered ? AppStyle.accentHover : AppStyle.accent
        opacity: button.enabled ? 1 : 0.4
        border.width: button.visualFocus ? 5 : button.quiet ? 2 : 0
        border.color: button.visualFocus ? AppStyle.highlight : AppStyle.line
    }
}
