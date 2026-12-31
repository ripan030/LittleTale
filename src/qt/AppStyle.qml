pragma Singleton
import QtQuick

// Text sizes and interface colours, in one place. Pictures keep their own.
QtObject {
    // Set from the reading preferences by Main.qml
    property bool night: false
    property int storySize: 28

    readonly property color background: night ? "#1c1712" : "#fbf4e8"
    readonly property color text: night ? "#f2e2c8" : "#2b2440"
    readonly property color line: night ? "#54463a" : "#d9cbb4"
    readonly property color accent: night ? "#e5a862" : "#5b3bb5"
    readonly property color accentHover: night ? "#f0bb7c" : "#7256cc"
    readonly property color accentDown: night ? "#c98d47" : "#452a93"
    readonly property color accentText: night ? "#1c1712" : "#ffffff"
    readonly property color talk: night ? "#f6c98a" : "#5b3bb5"
    readonly property color highlight: "#ffb300"
    readonly property color teal: "#2aa198"
    readonly property color skyTop: night ? "#2a2119" : "#ffe3d1"
    readonly property color farHill: night ? "#242619" : "#e3efd0"
    readonly property color nearHill: night ? "#2a2d1c" : "#d3e8c2"
    readonly property color paper: night ? "#28211a" : "#ffffff"
    readonly property color paperEdge: night ? "#3a3027" : "#f0e3cf"

    readonly property int textSize: 26
    readonly property int headingSize: 32
    readonly property int endSize: 48
}
