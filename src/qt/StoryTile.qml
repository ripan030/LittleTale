import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl  // IconImage, which tints an icon
import QtQuick.Layouts
import LittleTales.Backend

// One story in the library: its cover and title open it
Rectangle {
    id: tile
    property var story
    signal askToDelete()
    signal askForInfo()

    component Entry: MenuItem {
        id: entry
        property url picture
        implicitHeight: 48
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
        contentItem: RowLayout {
            spacing: 10
            IconImage {
                Layout.preferredWidth: 22
                Layout.preferredHeight: 22
                sourceSize: Qt.size(48, 48)
                source: entry.picture
                color: AppStyle.text
            }
            StoryText {
                text: entry.text
                font.pixelSize: 19
                horizontalAlignment: Text.AlignLeft
            }
        }
        background: Rectangle {
            radius: 12
            color: entry.down || entry.highlighted || entry.activeFocus
                   ? AppStyle.background : "transparent"
        }
    }

    component Rate: Entry {
        property string value
        readonly property bool chosen: tile.story.rating === value
        visible: tile.story.finished === true
        height: visible ? implicitHeight : 0
        picture: chosen ? "icons/star-filled.svg" : ""
        Accessible.checkable: true
        Accessible.checked: chosen
        onClicked: {
            menu.close()
            Story.rateStory(tile.story.id, value)
        }
    }

    implicitHeight: column.implicitHeight + 12
    radius: 20
    color: AppStyle.paper
    border { width: 2; color: AppStyle.line }

    ColumnLayout {
        id: column
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 6 }
        spacing: 0

        EnterButton {
            id: cover
            Layout.fillWidth: true
            padding: 4
            text: tile.story.title
            implicitWidth: 0
            implicitHeight: implicitContentHeight + 2 * padding
            onClicked: Story.openStory(tile.story.id)

            contentItem: ColumnLayout {
                spacing: 4
                ThemeArt {
                    theme: tile.story.theme
                    variant: tile.story.id % 8
                    Layout.fillWidth: true
                    Layout.preferredHeight: width * 0.6
                }
                StoryText {
                    text: cover.text
                    font.pixelSize: 19
                    font.bold: true
                    wrapMode: Text.WordWrap
                    elide: Text.ElideRight
                    maximumLineCount: 2
                    // Two lines' room, so the tiles line up
                    Layout.preferredHeight: 66
                    verticalAlignment: Text.AlignVCenter
                }
            }
            background: Rectangle {
                radius: 16
                color: "transparent"
                border.width: cover.visualFocus ? 4 : 0
                border.color: AppStyle.highlight
            }
        }

        RowLayout {
            spacing: 0
            Layout.leftMargin: 6

            StoryText {
                text: tile.story.progress || tile.story.date
                font.pixelSize: 15
                horizontalAlignment: Text.AlignLeft
            }
            IconButton {
                text: (tile.story.favourite ? "Unfavourite " : "Favourite ") + tile.story.title
                icon.source: tile.story.favourite ? "icons/star-filled.svg" : "icons/star.svg"
                tint: tile.story.favourite ? AppStyle.highlight : AppStyle.text
                onClicked: Story.setFavourite(tile.story.id, !tile.story.favourite)
            }
            // Delete is behind a menu, so a stray tap cannot reach it
            IconButton {
                id: more
                text: "More options for " + tile.story.title
                icon.source: "icons/more.svg"
                onClicked: menu.open()

                Menu {
                    id: menu
                    x: more.width - width
                    y: more.height
                    width: 200
                    padding: 4
                    margins: 8  // Moved as needed to stay inside the window
                    onOpened: info.forceActiveFocus(Qt.TabFocusReason)
                    background: Rectangle {
                        implicitWidth: 200
                        radius: 16
                        color: AppStyle.paper
                        border { width: 2; color: AppStyle.line }
                    }

                    Entry {
                        id: info
                        text: "Info"
                        picture: "icons/info.svg"
                        KeyNavigation.down: tile.story.finished ? loved : remove
                        onClicked: {
                            menu.close()
                            tile.askForInfo()
                        }
                    }
                    // What the child thought, for an answer given later
                    Rate {
                        id: loved
                        value: "loved"
                        text: "Loved it"
                        KeyNavigation.up: info
                        KeyNavigation.down: fine
                    }
                    Rate {
                        id: fine
                        value: "ok"
                        text: "It was OK"
                        KeyNavigation.up: loved
                        KeyNavigation.down: disliked
                    }
                    Rate {
                        id: disliked
                        value: "no"
                        text: "Not really"
                        KeyNavigation.up: fine
                        KeyNavigation.down: remove
                    }
                    Entry {
                        id: remove
                        text: "Delete story"
                        picture: "icons/trash.svg"
                        KeyNavigation.up: tile.story.finished ? disliked : info
                        onClicked: {
                            menu.close()
                            tile.askToDelete()
                        }
                    }
                }
            }
        }

        // Read and Play, where narration is part of the app
        Loader {
            readonly property var story: tile.story
            Layout.fillWidth: true
            active: typeof Narration !== "undefined"
            visible: active
            source: active ? "narration/StoryButtons.qml" : ""
        }
    }
}
