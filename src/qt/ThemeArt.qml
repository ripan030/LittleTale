import QtQuick
import LittleTales.Backend

// A small picture for a story theme drawn from simple shapes on a 200 x 120
// board and scaled to fit. A name without a picture gets a sun.
Item {
    id: art
    property string theme
    // 0 to 7, so that stories with the same theme do not look alike: four
    // skies, each also as a mirror picture
    property int variant: 0
    // A parent's theme: one of the pictures on a night sky
    readonly property string own: Story.themePictures[art.theme] || ""
    readonly property color daySky: ["#bfe6f7", "#ffd9bd", "#e4d8f7", "#cdeedd"][variant % 4]
    readonly property color nightSky: ["#2d2a63", "#16395c", "#4a2a5e", "#14453f"][variant % 4]

    Item {
        width: 200
        height: 120
        anchors.centerIn: parent
        scale: Math.min(art.width / width, art.height / height)

        // Magical Garden: a mango tree and a pond
        Rectangle {
            anchors.fill: parent
            visible: art.theme === "magical_forest"
            radius: 16
            clip: true
            color: art.daySky

            Rectangle { y: 86; width: 200; height: 34; radius: 16; color: "#7cc36a" }
            Item {
                anchors.fill: parent
                transform: Scale { origin.x: 100; xScale: art.variant >= 4 ? -1 : 1 }

                Rectangle { x: 156; y: 12; width: 28; height: 28; radius: 14; color: "#ffc933" }
                Rectangle { x: 62; y: 56; width: 16; height: 46; radius: 4; color: "#8a5a3b" }
                Rectangle { x: 28; y: 30; width: 54; height: 46; radius: 23; color: "#3f9b52" }
                Rectangle { x: 62; y: 28; width: 54; height: 46; radius: 23; color: "#3f9b52" }
                Rectangle { x: 44; y: 10; width: 56; height: 50; radius: 25; color: "#4fae5f" }
                Rectangle { x: 44; y: 44; width: 11; height: 15; radius: 6; color: "#ffb300" }
                Rectangle { x: 90; y: 48; width: 11; height: 15; radius: 6; color: "#ffb300" }
                Rectangle { x: 68; y: 26; width: 11; height: 15; radius: 6; color: "#ffb300" }
                Rectangle { x: 120; y: 94; width: 64; height: 18; radius: 9; color: "#5bbfe0" }
            }
        }

        // Trip to the Moon: a rocket, a smiling moon and stars
        Rectangle {
            anchors.fill: parent
            visible: art.theme === "space_exploration"
            radius: 16
            clip: true
            color: art.nightSky

            Item {
                anchors.fill: parent
                transform: Scale { origin.x: 100; xScale: art.variant >= 4 ? -1 : 1 }

                Repeater {
                    model: [[18, 18], [96, 14], [118, 88], [30, 96], [182, 92], [70, 40]]
                    Rectangle {
                        x: modelData[0]; y: modelData[1]
                        width: 7; height: 7; rotation: 45
                        color: "#ffe9a8"
                    }
                }
                Rectangle { x: 124; y: 18; width: 62; height: 62; radius: 31; color: "#ffe9a8" }
                Rectangle { x: 140; y: 40; width: 7; height: 7; radius: 4; color: art.nightSky }
                Rectangle { x: 162; y: 40; width: 7; height: 7; radius: 4; color: art.nightSky }
                // The smile: the lower half of a ring
                Item {
                    x: 143; y: 56; width: 24; height: 10; clip: true
                    Rectangle {
                        y: -12; width: 24; height: 22; radius: 11
                        color: "transparent"
                        border { width: 3; color: art.nightSky }
                    }
                }

                Item {
                    x: 56; y: 34; width: 34; height: 70
                    rotation: 35

                    Rectangle { x: 11; y: 56; width: 12; height: 20; radius: 6; color: "#ff8a3d" }
                    Rectangle { x: -4; y: 40; width: 14; height: 22; radius: 5; color: "#e5484d" }
                    Rectangle { x: 24; y: 40; width: 14; height: 22; radius: 5; color: "#e5484d" }
                    Rectangle { x: 4; y: 0; width: 26; height: 62; radius: 13; color: "#f4f4fb" }
                    Rectangle { x: 10; y: 16; width: 14; height: 14; radius: 7; color: "#5bbfe0" }
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            visible: art.own !== ""
            radius: 16
            // Themes made one after another get different skies
            color: ["#2d2a63", "#16395c", "#4a2a5e", "#14453f"]
                       [(art.variant + Number(art.theme.split("-")[1] || 0) + 2) % 4]
            Image {
                anchors { fill: parent; margins: 12 }
                source: art.own !== "" ? "scenes/" + art.own + ".svg" : ""
                sourceSize: Qt.size(560, 440)
                fillMode: Image.PreserveAspectFit
                transform: Scale { origin.x: 88; xScale: art.variant >= 4 ? -1 : 1 }
            }
        }

        Rectangle {
            anchors.centerIn: parent
            visible: art.own === "" && ["magical_forest", "space_exploration"]
                         .indexOf(art.theme) < 0
            width: 90
            height: 90
            radius: 45
            color: AppStyle.highlight
        }
    }
}
