import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LittleTales.Backend

// Home: the story to continue and every saved story
Item {
    id: library
    signal open(string section)

    readonly property bool hasStories: Story.hasStories
    readonly property bool hasContinue: Story.continueStory.id !== undefined
    readonly property bool compact: height < 560
    readonly property bool wide: width >= 700
    // As wide as PageFrame makes its column
    readonly property real contentWidth: Math.min(width - 64, 1040)
    property var deleting: null  // The story being asked about
    property var showing: null   // The story whose cost is shown
    readonly property bool hasSuggestion: Story.suggestion.text !== undefined

    // A story idea from what the child liked. In a short window it follows the
    // covers, so that they show without scrolling.
    Component {
        id: suggestion
        Rectangle {
            implicitHeight: offer.implicitHeight + 2 * offer.anchors.margins
            radius: 24
            color: AppStyle.paper
            border { width: 2; color: AppStyle.line }

            GridLayout {
                id: offer
                anchors {
                    left: parent.left; right: parent.right; top: parent.top
                    margins: library.compact ? 10 : 16
                }
                columns: library.wide ? 3 : 1
                columnSpacing: 16
                rowSpacing: 8

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    StoryText {
                        text: "An idea for tonight"
                        color: AppStyle.accent
                        font.pixelSize: 16
                        horizontalAlignment: Text.AlignLeft
                    }
                    StoryText {
                        text: Story.suggestion.text || ""
                        font.pixelSize: library.compact ? 20 : AppStyle.textSize
                        font.bold: true
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignLeft
                    }
                }
                BigButton {
                    Layout.alignment: Qt.AlignHCenter
                    compact: true
                    text: "Write this"
                    onClicked: Story.acceptSuggestion()
                }
                BigButton {
                    Layout.alignment: Qt.AlignHCenter
                    compact: true
                    quiet: true
                    text: "Something else"
                    onClicked: Story.dismissSuggestion()
                }
            }
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: library.deleting !== null
        onActivated: library.deleting = null
    }

    PageFrame {
        anchors.fill: parent
        maxWidth: 1040
        centred: !library.hasStories
        enabled: library.deleting === null && library.showing === null

        header: RowLayout {
            Layout.fillWidth: true
            Layout.maximumWidth: 1040
            Layout.alignment: Qt.AlignHCenter
            spacing: 12

            // The child's name leads back to the other profiles
            EnterButton {
                id: who
                Layout.fillWidth: true
                padding: 6
                text: "Story time with " + Story.childName
                Accessible.name: text + ". Change child"
                onClicked: Story.showProfiles()
                contentItem: StoryText {
                    text: who.text + " \u25BE"
                    // One line: a wrapped title could make the header very tall
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    font.pixelSize: !library.wide ? AppStyle.textSize : AppStyle.headingSize
                    font.bold: true
                    horizontalAlignment: Text.AlignLeft
                }
                background: Rectangle {
                    radius: 16
                    color: "transparent"
                    border.width: who.visualFocus ? 4 : 0
                    border.color: AppStyle.highlight
                }
            }
            BigButton {
                visible: library.hasStories
                compact: library.compact
                // The lesser action while there is a story to continue
                quiet: library.hasContinue
                text: "New story"
                icon.source: "icons/plus.svg"
                onClicked: library.open("themes")
                Component.onCompleted: if (visible && !library.hasContinue) forceActiveFocus(Qt.TabFocusReason)
            }
            IconButton {
                text: "Settings"
                icon.source: "icons/settings.svg"
                onClicked: library.open("settings")
            }
        }

        // The story in progress. A short window keeps it to one row, so that the
        // covers below show without scrolling.
        Rectangle {
            visible: library.hasContinue
            Layout.fillWidth: true
            implicitHeight: latest.implicitHeight + 2 * latest.anchors.margins
            radius: 24
            color: AppStyle.paper
            border { width: 2; color: AppStyle.line }

            GridLayout {
                id: latest
                anchors {
                    left: parent.left; right: parent.right; top: parent.top
                    margins: library.compact ? 10 : 16
                }
                columns: library.compact ? 2 : library.wide ? 3 : 1
                columnSpacing: library.compact ? 12 : 20
                rowSpacing: 8

                ThemeArt {
                    visible: library.wide && !library.compact
                    theme: Story.continueStory.theme || ""
                    variant: (Story.continueStory.id || 0) % 8
                    Layout.preferredWidth: 220
                    Layout.preferredHeight: 132
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 2
                    StoryText {
                        visible: !library.compact
                        text: "Continue last story"
                        color: AppStyle.accent
                        font.pixelSize: 16
                        horizontalAlignment: Text.AlignLeft
                    }
                    StoryText {
                        text: Story.continueStory.title || ""
                        font.pixelSize: library.compact ? 20 : AppStyle.textSize
                        font.bold: true
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft
                    }
                    StoryText {
                        visible: !library.compact
                        text: Story.continueStory.progress || ""
                        font.pixelSize: 16
                        horizontalAlignment: Text.AlignLeft
                    }
                }
                BigButton {
                    Layout.alignment: Qt.AlignHCenter
                    compact: library.compact
                    text: "Continue"
                    icon.source: "icons/next.svg"
                    iconAfter: true
                    onClicked: Story.openStory(Story.continueStory.id)
                    Component.onCompleted: if (library.hasContinue) forceActiveFocus(Qt.TabFocusReason)
                }
            }
        }

        Loader {
            Layout.fillWidth: true
            active: library.hasSuggestion && !library.compact
            visible: active
            sourceComponent: suggestion
        }

        StoryText {
            visible: library.hasStories
            text: "My stories"
            font.bold: true
            horizontalAlignment: Text.AlignLeft
        }
        GridLayout {
            id: grid
            readonly property real tileWidth:
                (library.contentWidth - (columns - 1) * columnSpacing) / columns
            visible: library.hasStories
            Layout.fillWidth: true
            columns: Math.max(1, Math.min(4, Math.floor(
                (library.contentWidth + 16) / (library.compact ? 196 : 236))))
            columnSpacing: 16
            rowSpacing: 16

            Repeater {
                model: Story.library
                StoryTile {
                    story: model.entry
                    Layout.preferredWidth: grid.tileWidth
                    onAskToDelete: library.deleting = story
                    onAskForInfo: library.showing = story
                }
            }
        }

        Loader {
            Layout.fillWidth: true
            active: library.hasSuggestion && library.compact
            visible: active
            sourceComponent: suggestion
        }

        // The first visit
        ThemeArt {
            visible: !library.hasStories && !library.compact
            theme: "magical_forest"
            Layout.preferredWidth: 360
            Layout.preferredHeight: 216
            Layout.alignment: Qt.AlignHCenter
        }
        StoryText {
            visible: !library.hasStories
            text: "No stories yet"
            font.pixelSize: AppStyle.headingSize
            font.bold: true
        }
        StoryText {
            visible: !library.hasStories
            text: "Your stories are saved here, so you can read them again."
            font.pixelSize: 19
        }
        BigButton {
            visible: !library.hasStories
            Layout.alignment: Qt.AlignHCenter
            text: "Make your first story"
            icon.source: "icons/plus.svg"
            onClicked: library.open("themes")
            Component.onCompleted: if (visible) forceActiveFocus(Qt.TabFocusReason)
        }
    }

    Loader {
        anchors.fill: parent
        active: library.showing !== null
        sourceComponent: UsageDialog {
            title: library.showing ? library.showing.title : ""
            usage: Story.storyUsage(library.showing.id)
            onClosed: library.showing = null
        }
    }

    // Deleting cannot be undone, so it asks first
    Loader {
        anchors.fill: parent
        active: library.deleting !== null
        sourceComponent: ConfirmDialog {
            title: "Delete \u201C" + (library.deleting ? library.deleting.title : "") + "\u201D?"
            message: "You cannot get it back."
            compact: library.compact
            onKept: library.deleting = null
            onConfirmed: {
                const id = library.deleting.id
                library.deleting = null
                Story.deleteStory(id)
            }
        }
    }
}
