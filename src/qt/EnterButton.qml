import QtQuick
import QtQuick.Controls

// Qt presses a focused button with Space; this adds Enter. A key held down
// counts once.
Button {
    Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) clicked() }
    Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) clicked() }
}
