import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LittleTales.Backend

// For parents: the children, dark mode, privacy and the version
Item {
    id: settings
    signal open(string section)

    property bool editing: false
    property var edited: null    // The profile being changed; null adds one
    property var deleting: null  // The profile being asked about
    property bool deletingAll: false
    property bool editingTheme: false
    property var editedTheme: null    // As `edited`, for a theme
    property var deletingTheme: null
    readonly property var usage: Story.totalUsage()  // Read once, on opening
    readonly property bool asking: deleting !== null || deletingAll || deletingTheme !== null
    readonly property bool modal: editing || editingTheme || asking

    function editTheme(theme) {
        editedTheme = theme
        editingTheme = true
    }

    function edit(profile) {
        edited = profile
        editing = true
    }
    function stopAsking() {
        deleting = null
        deletingAll = false
        deletingTheme = null
    }

    Shortcut {
        sequence: "Escape"
        enabled: settings.modal
        onActivated: {
            if (settings.asking) settings.stopAsking()
            else {
                settings.editing = false
                settings.editingTheme = false
            }
        }
    }

    component Heading: StoryText {
        font.bold: true
        horizontalAlignment: Text.AlignLeft
    }
    component Line: StoryText {
        font.pixelSize: 19
        horizontalAlignment: Text.AlignLeft
    }
    component Small: BigButton {
        quiet: true
        compact: true
        implicitWidth: Math.max(90, implicitContentWidth + 32)
        font.pixelSize: 19
    }
    component Card: Rectangle {
        default property alias content: inside.data
        Layout.fillWidth: true
        implicitHeight: inside.implicitHeight + 24
        radius: 20
        color: AppStyle.paper
        border { width: 2; color: AppStyle.line }
        ColumnLayout {
            id: inside
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 }
            spacing: 10
        }
    }

    PageFrame {
        anchors.fill: parent
        visible: !settings.editing && !settings.editingTheme
        enabled: !settings.asking
        centred: false
        spacing: 10

        StoryText {
            text: "Settings"
            font.pixelSize: AppStyle.headingSize
            font.bold: true
        }

        Heading { text: "Profiles" }
        Card {
            Repeater {
                model: Story.profiles
                ColumnLayout {
                    id: child
                    readonly property var avatar: (Avatar.revision, Avatar.info(modelData.id))
                    spacing: 4
                    RowLayout {
                        spacing: 8
                        Line {
                            text: modelData.name + ", " + modelData.age + " years"
                            // As in ProfileForm: a row beside buttons must not wrap
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                        }
                        Small {
                            text: "Edit"
                            objectName: "Edit " + modelData.name
                            Accessible.name: objectName
                            onClicked: settings.edit(modelData)
                        }
                        Small {
                            text: "Delete"
                            objectName: "Delete " + modelData.name
                            Accessible.name: objectName
                            onClicked: settings.deleting = modelData
                        }
                    }
                    PhotoControls {
                        id: childPhoto
                        objectName: "photoControls " + modelData.name
                        who: modelData.name
                        photo: child.avatar.photo
                        picture: child.avatar.picture
                        frame: child.avatar.frame
                        onFramed: (x, y, zoom) => Avatar.setFrame(modelData.id, x, y, zoom)
                        onPicked: (file) => childPhoto.error = Avatar.setPhoto(modelData.id, file)
                        onRemoved: Avatar.removePhoto(modelData.id)
                    }
                    StoryText {
                        visible: text !== ""
                        text: child.avatar.error !== "" ? child.avatar.error
                              : child.avatar.state === "generating" ? "Making the avatar\u2026"
                              : child.avatar.state === "saved" && Avatar.modelState !== "ready"
                                ? "Waiting for the avatar model." : ""
                        font.pixelSize: 17
                        horizontalAlignment: Text.AlignLeft
                    }
                    RowLayout {
                        visible: child.avatar.hasPhoto
                        spacing: 8
                        Small {
                            visible: Avatar.modelState === "ready"
                                     && (child.avatar.state === "saved"
                                         || child.avatar.state === "declined")
                            text: "Try avatar"
                            objectName: "Try avatar " + modelData.name
                            Accessible.name: objectName
                            onClicked: Avatar.tryAvatar(modelData.id)
                        }
                        Small {
                            visible: child.avatar.state === "chosen"
                            text: "Use no avatar"
                            objectName: "Use no avatar " + modelData.name
                            Accessible.name: objectName
                            onClicked: Avatar.decline(modelData.id)
                        }
                    }
                }
            }
            Line {
                visible: Avatar.modelState !== "ready"
                text: Avatar.modelState === "downloading" ? "Downloading the avatar model\u2026"
                      : Avatar.modelState === "failed"
                        ? "The avatar model could not be downloaded."
                        : "The avatar model has not been downloaded."
                font.pixelSize: 17
            }
            Small {
                visible: Avatar.modelState === "failed"
                text: "Retry download"
                onClicked: Avatar.downloadModels()
            }
            Small {
                text: "Add profile"
                icon.source: "icons/plus.svg"
                onClicked: settings.edit(null)
            }
        }

        Heading { text: "My themes" }
        Card {
            Repeater {
                model: Story.ownThemes
                RowLayout {
                    spacing: 8
                    Line {
                        text: modelData.name
                        textFormat: Text.PlainText
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                    }
                    Small {
                        text: "Edit"
                        objectName: "Edit theme " + modelData.name
                        Accessible.name: objectName
                        onClicked: settings.editTheme(modelData)
                    }
                    Small {
                        text: "Delete"
                        objectName: "Delete theme " + modelData.name
                        Accessible.name: objectName
                        onClicked: settings.deletingTheme = modelData
                    }
                }
            }
            Small {
                text: "Add theme"
                icon.source: "icons/plus.svg"
                onClicked: settings.editTheme(null)
            }
        }

        Heading { text: "Appearance" }
        Card {
            EnterButton {
                id: dark
                Layout.fillWidth: true
                padding: 4
                text: "Dark mode"
                Accessible.role: Accessible.CheckBox
                Accessible.checked: Story.night
                onClicked: Story.night = !Story.night
                contentItem: RowLayout {
                    Line { text: dark.text }
                    Rectangle {
                        implicitWidth: 56
                        implicitHeight: 32
                        radius: 16
                        color: Story.night ? AppStyle.accent : AppStyle.line
                        Rectangle {
                            x: Story.night ? parent.width - width - 4 : 4
                            anchors.verticalCenter: parent.verticalCenter
                            width: 24
                            height: 24
                            radius: 12
                            color: AppStyle.paper
                        }
                    }
                }
                background: Rectangle {
                    radius: 12
                    color: "transparent"
                    border.width: dark.visualFocus ? 3 : 0
                    border.color: AppStyle.highlight
                }
            }
        }

        Heading { text: "Privacy" }
        Card {
            Line {
                text: "To write a story, the child's name, age, pronoun and favourite things, and the words of your own themes, are sent to Google. A child's photo and avatar stay on this computer. The models that draw avatars are downloaded from Hugging Face and GitHub."
            }
            Small {
                text: "Delete all data"
                icon.source: "icons/trash.svg"
                onClicked: settings.deletingAll = true
            }
        }

        Heading { text: "Usage and cost" }
        Card {
            Line {
                visible: settings.usage.lines.length === 0
                text: "Nothing yet"
            }
            UsageTable {
                visible: settings.usage.lines.length > 0
                usage: settings.usage
                Layout.fillWidth: true
            }
            StoryText {
                visible: settings.usage.lines.length > 0
                text: "Includes deleted and failed stories. Estimate at prices of "
                      + settings.usage.date + "."
                font.pixelSize: 14
                horizontalAlignment: Text.AlignLeft
            }
        }

        Heading { text: "About" }
        Card {
            Line { text: "LittleTales, version " + Qt.application.version }
            Line { text: "Font: Baloo 2, under the SIL Open Font License" }
        }

        footer: BigButton {
            Layout.alignment: Qt.AlignHCenter
            compact: true
            text: "Back"
            icon.source: "icons/back.svg"
            onClicked: settings.open("library")
            Component.onCompleted: forceActiveFocus(Qt.TabFocusReason)
        }
    }

    Loader {
        anchors.fill: parent
        active: settings.editing
        sourceComponent: ProfileForm {
            profile: settings.edited
            title: settings.edited ? "Edit profile" : "New profile"
            onSaved: settings.editing = false
            onCancelled: settings.editing = false
        }
    }

    Loader {
        anchors.fill: parent
        active: settings.editingTheme
        sourceComponent: ThemeForm {
            theme: settings.editedTheme
            onSaved: settings.editingTheme = false
            onCancelled: settings.editingTheme = false
        }
    }

    // Deleting cannot be undone, so it asks first
    Loader {
        anchors.fill: parent
        active: settings.asking
        sourceComponent: ConfirmDialog {
            easyToRedo: settings.deletingTheme !== null
            keepText: settings.deletingTheme ? "Keep" : "Keep it"
            title: settings.deletingTheme ? "Delete \u201C" + settings.deletingTheme.name + "\u201D?"
                   : settings.deleting ? "Delete " + settings.deleting.name + "'s profile?"
                                       : "Delete all data?"
            message: settings.deletingTheme ? "Stories already made with it are kept."
                     : settings.deleting
                     ? settings.deleting.name + "'s stories are deleted too. You cannot get them back."
                     : "Every profile, story and theme is deleted. You cannot get them back."
            onKept: settings.stopAsking()
            onConfirmed: {
                const profile = settings.deleting
                const theme = settings.deletingTheme
                settings.stopAsking()
                if (theme) Story.deleteTheme(theme.id)
                else if (profile) Story.deleteProfile(profile.id)
                else Story.deleteAllData()
            }
        }
    }
}
