import QtQuick
import QtQuick.Dialogs

// The system's file dialog. Kept apart and loaded when asked for, so that
// without the Dialogs module only adding a photo is lost.
Item {
    id: picker
    signal picked(url file)
    signal closed()

    FileDialog {
        title: "Choose a portrait"
        nameFilters: ["Pictures (*.jpg *.jpeg *.png *.webp *.bmp)"]
        onAccepted: {
            picker.picked(selectedFile)
            picker.closed()
        }
        onRejected: picker.closed()
        Component.onCompleted: open()
    }
}
