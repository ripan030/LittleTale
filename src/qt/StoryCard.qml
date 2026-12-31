import QtQuick
import QtQuick.Layouts

// A sheet of paper for the story text
Rectangle {
    default property alias content: column.data

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 48
    radius: 24
    color: AppStyle.paper
    border { width: 2; color: AppStyle.paperEdge }

    ColumnLayout {
        id: column
        anchors {
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
            margins: 24
        }
        spacing: 20
    }
}
