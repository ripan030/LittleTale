import QtQuick
import QtQuick.Layouts

// A child's picture, with buttons to add, change and delete it
ColumnLayout {
    id: controls
    property url photo          // Empty without one
    property url picture        // The circle to show: the photo or an avatar
    property var frame: ({ x: 0.5, y: 0.5, zoom: 1 })
    property string who: ""     // Tells the buttons of several children apart
    property string error: ""
    readonly property bool hasPhoto: photo.toString() !== ""
    readonly property bool unreadable: hasPhoto && portrait.unreadable
    signal picked(url file)
    signal removed()
    signal framed(real x, real y, real zoom)

    spacing: 4

    Flow {
        Layout.fillWidth: true
        spacing: 8
        Portrait {
            id: portrait
            objectName: "photoThumbnail"
            source: controls.picture
            Accessible.name: controls.who === "" ? "Picture" : "Picture of " + controls.who
        }
        BigButton {
            quiet: true
            compact: true
            implicitWidth: Math.max(90, implicitContentWidth + 32)
            font.pixelSize: 19
            text: controls.hasPhoto ? "Change photo" : "Add photo"
            objectName: controls.who === "" ? text : text + " " + controls.who
            Accessible.name: objectName
            onClicked: {
                controls.error = ""
                picker.active = true
            }
        }
        BigButton {
            visible: controls.hasPhoto && !controls.unreadable
            quiet: true
            compact: true
            implicitWidth: Math.max(90, implicitContentWidth + 32)
            font.pixelSize: 19
            text: "Adjust"
            objectName: controls.who === "" ? text : text + " " + controls.who
            Accessible.name: objectName
            onClicked: editor.active = true
        }
        BigButton {
            visible: controls.hasPhoto
            quiet: true
            compact: true
            implicitWidth: Math.max(90, implicitContentWidth + 32)
            font.pixelSize: 19
            text: "Delete photo"
            objectName: controls.who === "" ? text : text + " " + controls.who
            Accessible.name: objectName
            onClicked: {
                controls.error = ""
                controls.removed()
            }
        }
    }
    Loader {
        id: editor
        active: false
        sourceComponent: FrameEditor {
            photo: controls.photo
            title: controls.who === "" ? "Adjust the picture"
                                       : "Adjust " + controls.who + "'s picture"
            start: controls.frame
            onSaved: (x, y, zoom) => controls.framed(x, y, zoom)
            onClosed: editor.active = false
            Component.onCompleted: open()
        }
    }
    StoryText {
        visible: text !== ""
        text: controls.unreadable ? "This picture can't be used." : controls.error
        color: AppStyle.accent
        font.pixelSize: 17
        horizontalAlignment: Text.AlignLeft
    }
    Loader {
        id: picker
        active: false
        source: "PhotoPicker.qml"
        onStatusChanged: {
            if (status === Loader.Error) {
                controls.error = "Install qml6-module-qtquick-dialogs to choose a picture."
                active = false
            }
        }
        Connections {
            target: picker.item
            function onPicked(file) { controls.picked(file) }
            function onClosed() { picker.active = false }
        }
    }
}
