import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Moves and zooms a circle over a photo, over the whole window. It gives back
// the frame and leaves the photo as it is.
Popup {
    id: editor
    property url photo
    property string title
    property var start: ({ x: 0.5, y: 0.5, zoom: 1 })
    signal saved(real x, real y, real zoom)

    // The frame, as parts of the photo's width and height
    property real centreX: start.x
    property real centreY: start.y
    property real zoom: start.zoom

    // Of the photo as drawn here
    readonly property real photoWidth: picture.width
    readonly property real photoHeight: picture.height
    readonly property real side: Math.min(photoWidth, photoHeight) / zoom

    function within(value, length) {
        if (length <= 0) return value
        const half = side / 2 / length
        return Math.min(1 - half, Math.max(half, value))
    }
    readonly property real shownX: within(centreX, photoWidth)
    readonly property real shownY: within(centreY, photoHeight)

    function move(across, down) {
        centreX = within(shownX + across / photoWidth, photoWidth)
        centreY = within(shownY + down / photoHeight, photoHeight)
    }

    parent: Overlay.overlay
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    background: Rectangle { color: AppStyle.background }

    // A circle of the frame. The ring of background colour rounds its corners.
    component Preview: Item {
        property int size
        implicitWidth: size
        implicitHeight: size
        clip: true
        Image {
            readonly property real scaled: editor.side > 0 ? parent.size / editor.side : 0
            source: editor.photo
            autoTransform: true
            sourceSize: picture.sourceSize
            width: editor.photoWidth * scaled
            height: editor.photoHeight * scaled
            x: parent.size / 2 - editor.shownX * width
            y: parent.size / 2 - editor.shownY * height
        }
        Rectangle {
            anchors.centerIn: parent
            width: parent.size * 2
            height: width
            radius: width / 2
            color: "transparent"
            border { width: parent.size / 2; color: AppStyle.background }
        }
    }

    contentItem: PageFrame {
        maxWidth: 640
        spacing: 12

        StoryText {
            text: editor.title
            font.pixelSize: AppStyle.headingSize
            font.bold: true
        }
        Flow {
            id: parts
            Layout.preferredWidth: Math.min(area.width + 24 + 180, parent.width)
            Layout.alignment: Qt.AlignHCenter
            spacing: 24

            Item {
                id: area
                // Small enough to show whole above the buttons
                height: Math.max(180, Math.min(360, editor.height - 180))
                width: height * 5 / 6
                activeFocusOnTab: true
                Accessible.role: Accessible.Graphic
                Accessible.name: "Photo. The arrow keys move the circle."
                Keys.onLeftPressed: editor.move(-6, 0)
                Keys.onRightPressed: editor.move(6, 0)
                Keys.onUpPressed: editor.move(0, -6)
                Keys.onDownPressed: editor.move(0, 6)

                Image {
                    id: picture
                    objectName: "framedPhoto"
                    readonly property real ratio: implicitHeight > 0
                                                  ? implicitWidth / implicitHeight : 1
                    anchors.centerIn: parent
                    width: Math.min(area.width, area.height * ratio)
                    height: width / ratio
                    source: editor.photo
                    autoTransform: true
                    sourceSize.height: 1080

                    // Shades all but the circle
                    Item {
                        anchors.fill: parent
                        clip: true
                        Rectangle {
                            readonly property real beyond: 800
                            width: editor.side + 2 * beyond
                            height: width
                            radius: width / 2
                            x: editor.shownX * picture.width - width / 2
                            y: editor.shownY * picture.height - height / 2
                            color: "transparent"
                            border { width: beyond; color: "#80000000" }
                        }
                    }
                    Rectangle {
                        width: editor.side
                        height: width
                        radius: width / 2
                        x: editor.shownX * picture.width - width / 2
                        y: editor.shownY * picture.height - height / 2
                        color: "transparent"
                        border { width: area.activeFocus ? 6 : 3; color: AppStyle.highlight }
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    preventStealing: true  // Or the page would scroll instead
                    cursorShape: Qt.SizeAllCursor
                    property point last
                    onPressed: (mouse) => {
                        last = Qt.point(mouse.x, mouse.y)
                        area.forceActiveFocus()
                    }
                    onPositionChanged: (mouse) => {
                        editor.move(mouse.x - last.x, mouse.y - last.y)
                        last = Qt.point(mouse.x, mouse.y)
                    }
                }
            }
            ColumnLayout {
                width: 180
                spacing: 10
                StoryText { text: "Preview"; font.pixelSize: 17 }
                Preview { size: 96; Layout.alignment: Qt.AlignHCenter }
                Preview { size: 44; Layout.alignment: Qt.AlignHCenter }
                StoryText { text: "Zoom"; font.pixelSize: 17 }
                Slider {
                    id: zoomer
                    objectName: "zoomSlider"
                    Layout.fillWidth: true
                    from: 1
                    to: 2.5  // avatar::kMaxZoom
                    stepSize: 0.05
                    value: editor.zoom
                    Accessible.name: "Zoom"
                    onMoved: editor.zoom = value
                }
                BigButton {
                    Layout.alignment: Qt.AlignHCenter
                    quiet: true
                    compact: true
                    font.pixelSize: 19
                    text: "Centre it"
                    onClicked: {
                        editor.centreX = 0.5
                        editor.centreY = 0.5
                        editor.zoom = 1
                        zoomer.value = 1
                    }
                }
            }
        }
        StoryText {
            text: "The photo itself is not changed. An avatar is made again from this circle."
            font.pixelSize: 17
        }

        footer: RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 16
            BigButton {
                quiet: true
                compact: true
                text: "Cancel"
                objectName: "Cancel adjusting"
                onClicked: editor.close()
            }
            BigButton {
                compact: true
                text: "Save"
                objectName: "Save framing"
                Component.onCompleted: forceActiveFocus(Qt.TabFocusReason)
                onClicked: {
                    editor.saved(editor.shownX, editor.shownY, editor.zoom)
                    editor.close()
                }
            }
        }
    }
}
