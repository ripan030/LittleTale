import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LittleTales.Backend

// Who the story is for: a card for each child, and the form for a new one
Item {
    id: profiles
    property bool adding: false
    readonly property bool first: Story.profiles.length === 0

    Shortcut {
        sequence: "Escape"
        enabled: profiles.adding
        onActivated: profiles.adding = false
    }

    Loader {
        anchors.fill: parent
        focus: true
        sourceComponent: profiles.adding || profiles.first ? form : picker
    }

    Component {
        id: form
        ProfileForm {
            title: "Who is this story for?"
            selectAfter: true
            canCancel: !profiles.first
            onCancelled: profiles.adding = false
        }
    }

    Component {
        id: picker
        PageFrame {
            StoryText {
                text: "Who is this story for?"
                font.pixelSize: AppStyle.headingSize
                font.bold: true
            }
            Flow {
                id: cards
                // Centres the row while it fits
                readonly property real wanted: (Story.profiles.length + 1) * (190 + spacing) - spacing
                Layout.preferredWidth: Math.min(wanted, parent.width)
                Layout.alignment: Qt.AlignHCenter
                spacing: 16

                Repeater {
                    model: Story.profiles
                    EnterButton {
                        id: card
                        width: 190
                        height: Math.max(200, implicitContentHeight + 2 * padding)
                        padding: 12
                        text: modelData.name + "\n" + modelData.age + " years"
                        font.pixelSize: AppStyle.textSize
                        Accessible.name: text
                        onClicked: Story.selectProfile(modelData.id)
                        Component.onCompleted: if (index === 0) forceActiveFocus(Qt.TabFocusReason)

                        contentItem: ColumnLayout {
                            spacing: 8
                            Portrait {
                                objectName: "profilePortrait " + modelData.name
                                Layout.alignment: Qt.AlignHCenter
                                size: 88
                                source: (Avatar.revision, Avatar.info(modelData.id).picture)
                                Accessible.ignored: true  // The card has the name
                            }
                            StoryText {
                                Layout.fillWidth: true
                                text: card.text
                                font: card.font
                                wrapMode: Text.WordWrap
                            }
                        }
                        background: Rectangle {
                            radius: 24
                            color: card.down || card.hovered ? AppStyle.background : AppStyle.paper
                            border.width: card.visualFocus ? 5 : 2
                            border.color: card.visualFocus ? AppStyle.highlight : AppStyle.line
                        }
                    }
                }
                BigButton {
                    width: 190
                    height: 200
                    text: "New profile"
                    icon.source: "icons/plus.svg"
                    onClicked: profiles.adding = true
                }
            }
        }
    }
}
