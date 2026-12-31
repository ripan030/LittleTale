import QtQuick

// Three dots that hop one after another while the story is written
Row {
    spacing: 20

    Repeater {
        model: [AppStyle.accent, AppStyle.highlight, AppStyle.teal]

        Item {
            width: 36
            height: 90

            Rectangle {
                id: dot
                width: 36
                height: 36
                radius: 18
                y: 54
                color: modelData

                SequentialAnimation on y {
                    loops: Animation.Infinite
                    PauseAnimation { duration: index * 150 }
                    NumberAnimation { to: 4; duration: 300; easing.type: Easing.OutQuad }
                    NumberAnimation { to: 54; duration: 300; easing.type: Easing.InQuad }
                    PauseAnimation { duration: (2 - index) * 150 }
                }
            }
        }
    }
}
