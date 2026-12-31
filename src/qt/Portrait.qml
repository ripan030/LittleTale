import QtQuick
import QtQuick.Controls.impl  // IconImage, which tints an icon

// A child's picture in a circle, or a figure when there is none to show
Rectangle {
    id: portrait
    property url source      // Already cut to a circle; empty without a picture
    property int size: 56
    readonly property bool unreadable: source.toString() !== "" && image.status === Image.Error

    implicitWidth: size
    implicitHeight: size
    radius: width / 2
    color: AppStyle.paper
    border { width: 2; color: AppStyle.line }
    Accessible.role: Accessible.Graphic

    IconImage {
        objectName: "portraitFigure"
        visible: image.status !== Image.Ready
        anchors.centerIn: parent
        width: Math.round(portrait.width * 0.6)
        height: width
        sourceSize: Qt.size(width, height)
        source: "icons/person.svg"
        color: AppStyle.accent
    }
    Image {
        id: image
        anchors { fill: parent; margins: portrait.border.width }
        source: portrait.source
        sourceSize.width: 2 * portrait.size
    }
}
