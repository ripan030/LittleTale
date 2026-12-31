import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LittleTales.Backend

// The themes to start a story with, and the way to make a new one
Item {
    id: picker
    signal open(string section)
    property bool modal: false  // The new theme form is open

    Shortcut {
        sequence: "Escape"
        enabled: picker.modal
        onActivated: picker.modal = false
    }

    // Made afresh when the form closes: a grid that changes while hidden keeps
    // its old places, and the tiles end up on top of each other
    Loader {
        anchors.fill: parent
        active: !picker.modal
        sourceComponent: themes
    }
    Component {
        id: themes
        PageFrame {

            StoryText {
                text: "Pick an adventure"
                font.pixelSize: AppStyle.headingSize
                font.bold: true
            }
            GridLayout {
                id: grid
                Layout.fillWidth: true
                columns: width >= 560 ? 2 : 1
                columnSpacing: 20
                rowSpacing: 20

                Repeater {
                    model: Story.themes
                    ThemeTile {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        text: modelData.name
                        theme: modelData.id
                        onClicked: Story.startStory(modelData.id)
                        Component.onCompleted: if (index === 0) forceActiveFocus(Qt.TabFocusReason)
                    }
                }

                EnterButton {
                    id: add
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    implicitHeight: 230
                    text: "Add your own"
                    onClicked: picker.modal = true
                    contentItem: Item {
                        Column {
                            anchors.centerIn: parent
                            spacing: 10
                            // Two bars, so that it takes the theme's accent colour
                            Item {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 40
                                height: 40
                                Rectangle { anchors.centerIn: parent; width: 40; height: 5; radius: 2; color: AppStyle.accent }
                                Rectangle { anchors.centerIn: parent; width: 5; height: 40; radius: 2; color: AppStyle.accent }
                            }
                            StoryText { text: add.text }
                        }
                    }
                    background: Rectangle {
                        radius: 24
                        color: add.hovered || add.down ? AppStyle.background : AppStyle.paper
                        border.width: add.visualFocus ? 5 : 0
                        border.color: AppStyle.highlight
                        // Qt has no dashed border, so it is drawn
                        Canvas {
                            anchors.fill: parent
                            visible: !add.visualFocus
                            property color line: AppStyle.line
                            onLineChanged: requestPaint()
                            onPaint: {
                                const c = getContext("2d")
                                c.reset()
                                c.strokeStyle = line
                                c.lineWidth = 3
                                c.setLineDash([4, 3])
                                c.beginPath()
                                c.roundedRect(2, 2, width - 4, height - 4, 22, 22)
                                c.stroke()
                            }
                        }
                    }
                }
            }

            footer: BigButton {
                Layout.alignment: Qt.AlignHCenter
                text: "Back"
                icon.source: "icons/back.svg"
                onClicked: picker.open("library")
            }
        }
    }

    Loader {
        anchors.fill: parent
        active: picker.modal
        sourceComponent: ThemeForm {
            onSaved: picker.modal = false
            onCancelled: picker.modal = false
        }
    }
}
