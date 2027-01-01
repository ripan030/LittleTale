import QtQuick
import QtQuick.Layouts
import LittleTales
import LittleTales.Backend

// A finished story being read aloud: the chapter being heard, laid out as the
// reading page is
PageFrame {
    id: page
    maxWidth: 1120
    centred: false
    spacing: 10
    readonly property bool modal: false  // Home asks this of its pages
    signal open(string section)          // and listens for this
    readonly property bool wide: width >= 800
    readonly property bool roomy: height >= 560
    readonly property string picture: {
        Avatar.revision  // Looked at again after each change
        return Avatar.info(Story.childId).picture
    }
    readonly property int chapter: Narration.chapter
    onChapterChanged: {
        page.toTop()
        sheet.toTop()
        turnPage.restart()
    }
    Shortcut { sequence: "Escape"; onActivated: Narration.leave() }
    Shortcut { sequence: "Right"; onActivated: Narration.jump(page.chapter + 1) }
    Shortcut { sequence: "Left"; onActivated: Narration.jump(page.chapter - 1) }

    component Bar: BigButton {
        quiet: true
        compact: true
    }

    header: RowLayout {
        spacing: 8
        Layout.fillWidth: true

        Bar {
            objectName: "listenHome"
            implicitWidth: Math.max(100, implicitContentWidth + 32)
            text: "Home"
            icon.source: "qrc:/LittleTales/icons/home.svg"
            onClicked: Narration.leave()
        }
        StoryText {
            text: page.width >= 700 ? Narration.title : ""
            font.bold: true
        }
        Repeater {
            model: [
                { label: "A\u2212", name: "Smaller text", step: -2 },
                { label: "A+", name: "Larger text", step: 2 },
                { label: Story.night ? "Day" : "Night", name: "Change colours", step: 0,
                  image: Story.night ? "sun" : "moon" }
            ]
            Bar {
                implicitWidth: Math.max(72, implicitContentWidth + 32)
                text: modelData.label
                icon.source: modelData.image
                             ? "qrc:/LittleTales/icons/" + modelData.image + ".svg" : ""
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
        text: Narration.title
        font.bold: true
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Portrait {
            visible: !page.wide
            source: visible ? page.picture : ""
            size: 44
            Accessible.name: "Picture of " + Story.childName
        }
        StoryText {
            objectName: "listenHeading"
            text: "Chapter " + page.chapter + ": " + Narration.chapterTitle
            color: AppStyle.accent
            font.pixelSize: 20
            horizontalAlignment: page.wide ? Text.AlignHCenter : Text.AlignLeft
        }
    }
    Row {
        Layout.alignment: Qt.AlignHCenter
        spacing: 8
        Repeater {
            model: Narration.chapterCount
            Rectangle {
                width: index === page.chapter - 1 ? 28 : 8
                height: 8
                radius: 4
                color: index === page.chapter - 1 ? AppStyle.accent : AppStyle.line
            }
        }
    }
    StoryText {
        objectName: "listenProblem"
        visible: Narration.unplayable
        text: "This chapter could not be played."
        color: AppStyle.accent
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 24

        ThemeArt {
            visible: page.wide
            theme: Narration.theme
            Layout.preferredWidth: 380
            Layout.preferredHeight: 228
            Layout.alignment: Qt.AlignTop

            Portrait {
                anchors { right: parent.right; bottom: parent.bottom; margins: 10 }
                size: 96
                border { width: 4; color: AppStyle.highlight }
                source: page.picture
                Accessible.name: "Picture of " + Story.childName
            }
        }
        SpokenText {
            id: sheet
            Layout.fillWidth: true
            Layout.fillHeight: true
            // Takes what room is left, so that the page itself need not scroll
            implicitHeight: 0
            Layout.minimumHeight: 120
            follows: !Narration.paused
            NumberAnimation on opacity { id: turnPage; from: 0.2; to: 1; duration: 300 }

            Repeater {
                model: Narration.paragraphs
                SpokenParagraph {
                    readonly property bool spoken: index === Narration.spokenParagraph
                    Layout.fillWidth: true
                    text: Story.markSpeech(modelData, AppStyle.talk)
                    from: spoken ? Narration.spokenStart : -1
                    to: spoken ? Narration.spokenEnd : -1
                    marker: Story.night ? "#6e5210" : "#ffe29a"
                    onPlaced: (marks) => sheet.show(this, marks)
                }
            }
        }
    }

    footer: RowLayout {
        Layout.alignment: Qt.AlignHCenter
        spacing: 16

        Bar {
            objectName: "previousChapter"
            visible: !Narration.ended && page.chapter > 1
            text: "\u2039 Chapter " + (page.chapter - 1)
            onClicked: Narration.jump(page.chapter - 1)
        }
        BigButton {
            id: pause
            objectName: "pause"
            compact: true
            visible: !Narration.ended
            enabled: !Narration.unplayable
            text: Narration.paused ? "Resume" : "Pause"
            onClicked: Narration.togglePause()
            Component.onCompleted: forceActiveFocus(Qt.TabFocusReason)
        }
        Bar {
            objectName: "nextChapter"
            visible: !Narration.ended && page.chapter < Narration.chapterCount
            text: "Chapter " + (page.chapter + 1) + " \u203A"
            onClicked: Narration.jump(page.chapter + 1)
        }
        Bar {
            objectName: "endHome"
            visible: Narration.ended
            text: "Home"
            onClicked: Narration.leave()
        }
        BigButton {
            objectName: "playAgain"
            compact: true
            visible: Narration.ended
            text: "Play again"
            onClicked: Narration.playAgain()
        }
    }
}
