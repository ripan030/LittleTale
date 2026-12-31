import QtQuick
import QtQuick.Layouts
import LittleTales.Backend

// Offers the avatars made for a child, over the home screen. It never comes up
// over a story being read.
Item {
    id: sheet

    // The first child with avatars waiting for an answer, or null
    readonly property var offer: {
        Avatar.revision  // Looked at again after each change
        if (Story.screen !== "home") return null
        for (const child of Story.profiles) {
            const avatar = Avatar.info(child.id)
            if (avatar.state === "suggested")
                return { id: child.id, name: child.name, suggestions: avatar.suggestions }
        }
        return null
    }
    visible: offer !== null

    Shortcut {
        sequence: "Escape"
        enabled: sheet.visible
        onActivated: Avatar.decline(sheet.offer.id)
    }

    // Takes the clicks meant for the page underneath
    MouseArea {
        anchors.fill: parent
        onWheel: (wheel) => wheel.accepted = true
    }
    Rectangle {
        anchors.fill: parent
        color: AppStyle.background
    }

    PageFrame {
        objectName: "avatarSuggestion"
        anchors.fill: parent

        // One avatar in the middle and its neighbours faded at the sides. A swipe
        // or the arrow keys bring the next one round, and Enter takes it.
        ColumnLayout {
            id: carousel
            objectName: "avatarCarousel"
            Layout.fillWidth: true
            spacing: 16

            readonly property var choices: sheet.offer ? sheet.offer.suggestions : []
            readonly property int count: choices.length
            readonly property int childId: sheet.offer ? sheet.offer.id : 0
            property int position: 0
            readonly property int current: Math.min(position, Math.max(count - 1, 0))
            readonly property var chosen: count > 0 ? choices[current] : null

            function step(by) { if (count > 1) position = (current + by + count) % count }
            function use() { if (chosen) Avatar.choose(sheet.offer.id, chosen.style) }
            function takeKeys() { if (visible) forceActiveFocus(Qt.TabFocusReason) }

            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: chosen ? "Use the " + chosen.label + " avatar" : ""
            Accessible.onPressAction: use()
            Keys.onLeftPressed: step(-1)
            Keys.onRightPressed: step(1)
            Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) use() }
            Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) use() }
            onChildIdChanged: position = 0
            onVisibleChanged: Qt.callLater(takeKeys)
            Component.onCompleted: Qt.callLater(takeKeys)

            Item {
                id: track
                objectName: "avatarTrack"
                Layout.fillWidth: true
                Layout.preferredHeight: side + 24
                clip: true

                readonly property real side: Math.min(220, width * 0.45)
                // Between the middles of two avatars: the side ones are whole where
                // there is room, and run off the edges where there is not
                readonly property real gap:
                    Math.max(side + 20, Math.min(width * 0.39, (width - side) / 2))
                property real drag: 0

                // Where the layer is at its thickest, and where it has cleared
                readonly property real clear: width > 0 ? (width - side - 24) / 2 / width : 0.3
                readonly property real thick: width > 0
                    ? Math.max(clear * 0.5, 0.58 - gap / width) : 0.1
                readonly property color veil: Qt.rgba(AppStyle.background.r,
                    AppStyle.background.g, AppStyle.background.b, 0.9)
                readonly property color open: Qt.rgba(AppStyle.background.r,
                    AppStyle.background.g, AppStyle.background.b, 0)

                Repeater {
                    model: carousel.choices
                    Image {
                        // Places from the middle, going the shorter way round
                        readonly property int place: {
                            const n = carousel.count
                            const k = (index - carousel.current + n) % n
                            return k > n / 2 ? k - n : k
                        }
                        property real shown: 0
                        property bool glide: false

                        // Slides one place; one going round the back just moves
                        function follow() {
                            glide = Math.abs(place - shown) <= 1
                            shown = place
                        }
                        onPlaceChanged: follow()
                        Component.onCompleted: { shown = place }
                        Behavior on shown {
                            enabled: glide
                            NumberAnimation { duration: 250; easing.type: Easing.OutCubic }
                        }

                        x: (track.width - width) / 2 + shown * track.gap + track.drag
                        y: 12
                        width: track.side
                        height: track.side
                        source: modelData.picture
                        sourceSize.width: 440
                        fillMode: Image.PreserveAspectFit
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: track.veil }
                        GradientStop { position: track.thick; color: track.veil }
                        GradientStop { position: track.clear; color: track.open }
                        GradientStop { position: 1 - track.clear; color: track.open }
                        GradientStop { position: 1 - track.thick; color: track.veil }
                        GradientStop { position: 1; color: track.veil }
                    }
                }

                Rectangle {
                    anchors.centerIn: parent
                    width: track.side + 16
                    height: width
                    radius: width / 2
                    color: "transparent"
                    border.width: 5
                    border.color: AppStyle.highlight
                }

                MouseArea {
                    anchors.fill: parent
                    preventStealing: true  // A swipe is not a scroll
                    property real from: 0
                    property bool swiped: false

                    function onMiddle(x) { return Math.abs(x - width / 2) <= track.side / 2 }

                    onPressed: (mouse) => {
                        from = mouse.x
                        swiped = false
                        carousel.forceActiveFocus(Qt.MouseFocusReason)
                    }
                    onPositionChanged: (mouse) => {
                        if (Math.abs(mouse.x - from) > 10) swiped = true
                        if (swiped) track.drag = mouse.x - from
                    }
                    onReleased: (mouse) => {
                        const moved = mouse.x - from
                        track.drag = 0
                        if (moved < -40) carousel.step(1)
                        else if (moved > 40) carousel.step(-1)
                        else if (!swiped && !onMiddle(mouse.x))
                            carousel.step(mouse.x < width / 2 ? -1 : 1)
                    }
                    onCanceled: track.drag = 0
                    onDoubleClicked: (mouse) => { if (onMiddle(mouse.x)) carousel.use() }
                }
            }

            StoryText {
                Layout.alignment: Qt.AlignHCenter
                visible: carousel.count > 1
                text: carousel.chosen ? carousel.chosen.label : ""
                font.bold: true
            }
            Row {
                Layout.alignment: Qt.AlignHCenter
                visible: carousel.count > 1
                spacing: 10
                Repeater {
                    model: carousel.count
                    Rectangle {
                        width: 10
                        height: width
                        radius: width / 2
                        color: index === carousel.current ? AppStyle.highlight : AppStyle.line
                    }
                }
            }
        }

        footer: BigButton {
            Layout.alignment: Qt.AlignHCenter
            quiet: true
            compact: true
            text: "Not now"
            onClicked: Avatar.decline(sheet.offer.id)
        }
    }
}
