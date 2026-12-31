import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LittleTales.Backend

// Makes or changes a child's profile
PageFrame {
    id: form
    property var profile: null  // As in Story.profiles; null for a new one
    property string title
    property bool selectAfter: false  // Go on to this child's stories
    property bool canCancel: true
    signal saved()
    signal cancelled()

    property int age: profile ? profile.age : 5
    property string pronoun: profile ? profile.pronoun : ""
    property string language: profile ? profile.language : "English"
    property var favourites: profile ? Array.from(profile.favourites) : []
    property string error: ""

    // The photo is applied on saving, so that Cancel leaves it as it was
    property url photoFile               // One just picked
    property bool photoRemoved: false
    property var newFrame: null          // As adjusted here; null leaves it
    readonly property var frame: newFrame ? newFrame
        : photoFile.toString() !== "" || photoRemoved || !avatar ? ({ x: 0.5, y: 0.5, zoom: 1 })
        : avatar.frame
    readonly property var avatar: (Avatar.revision, profile ? Avatar.info(profile.id) : null)

    maxWidth: 560
    spacing: 14

    function addFavourite() {
        const added = favourite.text.trim()
        if (added === "") return
        favourites = favourites.concat([added])
        favourite.text = ""
    }

    function save() {
        addFavourite()  // One typed but not yet added counts
        if (photo.unreadable) {
            error = "This picture can't be used."
            return
        }
        const select = selectAfter
        // Read now: with `select` this form is gone once the profile is saved
        const avatars = Avatar
        const picked = photoFile
        const removed = photoRemoved
        const framed = newFrame
        const shown = frame
        const result = Story.saveProfile({
            id: profile ? profile.id : 0, name: name.text, age: age,
            language: language, pronoun: pronoun, favourites: favourites
        }, select)
        if (result.error) {
            error = result.error
            return
        }
        let failure = ""
        if (picked.toString() !== "") {
            failure = avatars.setPhoto(result.id, picked, shown.x, shown.y, shown.zoom)
        } else if (removed) {
            avatars.removePhoto(result.id)
        } else if (framed) {
            avatars.setFrame(result.id, framed.x, framed.y, framed.zoom)
        }
        if (select) return  // This form is already gone
        if (failure !== "") error = failure
        else saved()
    }

    component Field: TextField {
        Layout.fillWidth: true
        implicitHeight: 52
        font.pixelSize: 20
        color: AppStyle.text
        placeholderTextColor: Qt.rgba(AppStyle.text.r, AppStyle.text.g, AppStyle.text.b, 0.5)
        background: Rectangle {
            radius: 12
            color: AppStyle.paper
            border { width: parent.activeFocus ? 3 : 2
                     color: parent.activeFocus ? AppStyle.highlight : AppStyle.line }
        }
    }
    component Label: StoryText {
        // Wrapping while the row still has no width leaves its buttons misplaced
        wrapMode: Text.NoWrap
        elide: Text.ElideRight
        font.pixelSize: 19
        horizontalAlignment: Text.AlignLeft
    }
    component Choice: BigButton {
        property bool chosen: false
        compact: true
        quiet: !chosen
        implicitWidth: Math.max(96, implicitContentWidth + 32)
        font.pixelSize: 20
        Accessible.checkable: true
        Accessible.checked: chosen
    }

    StoryText {
        text: form.title
        font.pixelSize: AppStyle.headingSize
        font.bold: true
    }

    Label { text: "Name" }
    Field {
        id: name
        objectName: "nameField"
        text: form.profile ? form.profile.name : ""
        maximumLength: 40
        Accessible.name: "Name"
        onAccepted: form.save()
        onTextEdited: form.error = ""
        Component.onCompleted: forceActiveFocus(Qt.TabFocusReason)
    }

    RowLayout {
        spacing: 12
        Label { text: "Age" }
        Choice {
            text: "\u2212"
            objectName: "Younger"
            Accessible.name: objectName
            onClicked: form.age = Math.max(2, form.age - 1)
        }
        Label {
            text: form.age
            Layout.fillWidth: false
        }
        Choice {
            text: "+"
            objectName: "Older"
            Accessible.name: objectName
            onClicked: form.age = Math.min(12, form.age + 1)
        }
    }

    RowLayout {
        spacing: 12
        Label { text: "In stories, call them" }
        Choice {
            text: "she"
            chosen: form.pronoun === text
            onClicked: form.pronoun = chosen ? "" : text
        }
        Choice {
            text: "he"
            chosen: form.pronoun === text
            onClicked: form.pronoun = chosen ? "" : text
        }
    }

    RowLayout {
        spacing: 12
        Label { text: "Language" }
        Choice {
            text: "English"
            chosen: form.language === text
            onClicked: form.language = text
        }
        Choice {
            text: "Hindi"
            chosen: form.language === text
            onClicked: form.language = text
        }
    }

    Label { text: "Photo (optional). It stays on this computer." }
    PhotoControls {
        id: photo
        objectName: "photoControls"
        photo: form.photoFile.toString() !== "" ? form.photoFile
               : form.photoRemoved || !form.avatar ? "" : form.avatar.photo
        // A new photo drops the avatars made from the old one, so it shows at once
        // A new frame drops them too
        picture: form.photoFile.toString() !== ""
                 ? Avatar.preview(form.photoFile, form.frame.x, form.frame.y, form.frame.zoom)
                 : form.photoRemoved || !form.avatar ? ""
                 : form.newFrame ? Avatar.preview(form.avatar.file, form.frame.x, form.frame.y,
                                                  form.frame.zoom)
                 : form.avatar.picture
        frame: form.frame
        onFramed: (x, y, zoom) => form.newFrame = { x: x, y: y, zoom: zoom }
        onPicked: (file) => {
            form.photoFile = file
            form.photoRemoved = false
            form.newFrame = null
            form.error = ""
        }
        onRemoved: {
            form.photoFile = ""
            form.photoRemoved = true
            form.newFrame = null
        }
    }

    Label { text: "Favourite things (optional)" }
    Flow {
        Layout.fillWidth: true
        visible: form.favourites.length > 0
        spacing: 8
        Repeater {
            model: form.favourites
            Choice {
                text: modelData + "  \u00D7"
                Accessible.name: "Remove " + modelData
                onClicked: form.favourites = form.favourites.filter((_, i) => i !== index)
            }
        }
    }
    RowLayout {
        spacing: 8
        visible: form.favourites.length < 10
        Field {
            id: favourite
            placeholderText: "food: mango"
            maximumLength: 60
            Accessible.name: "Favourite thing"
            onAccepted: form.addFavourite()
        }
        Choice {
            text: "Add"
            onClicked: form.addFavourite()
        }
    }

    footer: ColumnLayout {
        Layout.alignment: Qt.AlignHCenter
        StoryText {
            visible: form.error !== ""
            text: form.error
            Layout.preferredWidth: Math.min(520, form.width - 32)
            font.pixelSize: 19
            color: AppStyle.accent
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 16
            BigButton {
                visible: form.canCancel
                quiet: true
                compact: true
                text: "Cancel"
                onClicked: form.cancelled()
            }
            BigButton {
                compact: true
                text: form.profile ? "Save" : "Create profile"
                onClicked: form.save()
            }
        }
    }
}
