import QtQuick

// The scenery behind every page: an evening sky, a few stars and two hills.
// It stays pale so that text on top is easy to read.
Rectangle {
    id: sky
    gradient: Gradient {
        GradientStop { position: 0.0; color: AppStyle.skyTop }
        GradientStop { position: 0.6; color: AppStyle.background }
    }
    clip: true

    Repeater {
        // Each star: how far across, how far down, and its size
        model: [[0.06, 0.12, 14], [0.17, 0.33, 9], [0.88, 0.09, 12],
                [0.94, 0.38, 16], [0.79, 0.24, 8], [0.04, 0.55, 8]]

        Rectangle {
            x: modelData[0] * sky.width
            y: modelData[1] * sky.height
            width: modelData[2]
            height: width
            radius: 2
            rotation: 45
            color: AppStyle.highlight
            opacity: 0.45
        }
    }

    // A hill is the top of a wide, flat circle
    Rectangle {
        width: sky.width * 1.1
        height: width
        radius: width / 2
        x: -sky.width * 0.45
        y: sky.height - 90
        color: AppStyle.farHill
    }
    Rectangle {
        width: sky.width * 1.3
        height: width
        radius: width / 2
        x: sky.width * 0.15
        y: sky.height - 60
        color: AppStyle.nearHill
    }
}
