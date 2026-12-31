import QtQuick
import QtQuick.Layouts

// All text on screen uses this. Model output must never be read as rich text,
// which could load images from the web.
Text {
    Layout.fillWidth: true
    textFormat: Text.PlainText
    wrapMode: Text.Wrap
    horizontalAlignment: Text.AlignHCenter
    color: AppStyle.text
    font.pixelSize: AppStyle.textSize
}
