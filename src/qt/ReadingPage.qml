import QtQuick
import QtQuick.Layouts
import LittleTales.Backend

// A chapter for a parent to read aloud: a picture to show, and large text with
// the spoken lines marked.
PageFrame {
    id: page
    maxWidth: 1120
    centred: false
    spacing: 10
    readonly property bool wide: width >= 800
    readonly property bool roomy: height >= 560
    // The child's avatar or else photo, cut to a circle; empty without either
    readonly property string picture: {
        Avatar.revision  // Looked at again after each change
        return Avatar.info(Story.childId).picture
    }

    // The same page object shows every chapter, so scroll back up for each
    Connections {
        target: Story
        function onChanged() {
            page.toTop()
            turnPage.restart()
        }
    }
    Shortcut { sequence: "Right"; onActivated: Story.next() }
    Shortcut { sequence: "Left"; onActivated: Story.back() }

    header: RowLayout {
        spacing: 8
        Layout.fillWidth: true

        BigButton {
            quiet: true
            compact: true
            implicitWidth: Math.max(100, implicitContentWidth + 32)
            text: "Home"
            icon.source: "icons/home.svg"
            onClicked: Story.goHome()
        }
        StoryText {
            text: page.width >= 700 ? Story.storyTitle : ""
            font.bold: true
        }
        Repeater {
            model: [
                { label: "A\u2212", name: "Smaller text", step: -2 },
                { label: "A+", name: "Larger text", step: 2 },
                { label: Story.night ? "Day" : "Night", name: "Change colours", step: 0,
                  image: Story.night ? "icons/sun.svg" : "icons/moon.svg" }
            ]
            BigButton {
                quiet: true
                compact: true
                implicitWidth: Math.max(72, implicitContentWidth + 32)
                text: modelData.label
                icon.source: modelData.image || ""
                Accessible.name: modelData.name
                onClicked: {
                    if (modelData.step === 0) Story.night = !Story.night
                    else Story.storySize += modelData.step
                }
            }
        }
    }

    StoryText {
        visible: page.width < 700 && page.roomy
        text: Story.storyTitle
        font.bold: true
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        // Here when the window is too narrow for the story picture
        Portrait {
            objectName: "avatarPortrait"
            visible: !page.wide
            source: visible ? page.picture : ""
            size: 44
            Accessible.name: "Picture of " + Story.childName
        }
        StoryText {
            text: "Chapter " + Story.chapterNumber + ": " + Story.chapterTitle
            color: AppStyle.accent
            font.pixelSize: 20
            // Next to the portrait, when that is there
            horizontalAlignment: page.wide ? Text.AlignHCenter : Text.AlignLeft
        }
    }
    Row {
        Layout.alignment: Qt.AlignHCenter
        spacing: 8
        Repeater {
            model: Story.chapterCount
            Rectangle {
                width: index === Story.chapterNumber - 1 ? 28 : 8
                height: 8
                radius: 4
                color: index === Story.chapterNumber - 1 ? AppStyle.accent : AppStyle.line
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 24

        ThemeArt {
            visible: page.wide
            theme: Story.themeId
            Layout.preferredWidth: 380
            Layout.preferredHeight: 228
            Layout.alignment: Qt.AlignTop

            // The child, on the corner of the picture
            Portrait {
                objectName: "avatarMedallion"
                anchors { right: parent.right; bottom: parent.bottom; margins: 10 }
                size: 96
                border { width: 4; color: AppStyle.highlight }
                source: page.picture
                Accessible.name: "Picture of " + Story.childName
            }
        }
        StoryCard {
            Layout.fillHeight: true
            // A new chapter fades in
            NumberAnimation on opacity { id: turnPage; from: 0.2; to: 1; duration: 300 }

            Repeater {
                model: Story.paragraphs
                StoryText {
                    objectName: "storyParagraph"
                    // Safe as rich text only because markSpeech escapes it
                    textFormat: Text.StyledText
                    text: Story.markSpeech(modelData, AppStyle.talk)
                    font.pixelSize: AppStyle.storySize
                    horizontalAlignment: Text.AlignLeft
                    lineHeight: 1.0
                }
            }
        }
    }

    // Stays in view however long the chapter is
    footer: NavBar {
        showPrevious: Story.canGoBack
        Component.onCompleted: nextButton.forceActiveFocus(Qt.TabFocusReason)
    }
}
