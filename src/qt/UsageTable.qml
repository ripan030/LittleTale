import QtQuick
import QtQuick.Layouts

// Tokens and cost, one row for each model, under a heading for each half of the
// story and above the total
ColumnLayout {
    id: table
    property var usage  // As Story.storyUsage gives it
    // Too little room for four columns: each row takes two lines
    readonly property bool narrow: width < 440
    spacing: 4

    component Cell: StoryText {
        font.pixelSize: 16
        horizontalAlignment: Text.AlignRight
    }
    component Row_: GridLayout {
        property string name
        property string input
        property string output
        property string cost
        property bool bold: false
        property bool heading: false
        Layout.fillWidth: true
        columns: table.narrow ? 3 : 4
        columnSpacing: 8
        rowSpacing: 0

        Cell {
            text: parent.name
            Layout.columnSpan: table.narrow ? 3 : 1
            font.bold: parent.bold
            font.pixelSize: parent.heading ? 14 : 16
            horizontalAlignment: Text.AlignLeft
        }
        Repeater {
            model: [parent.input, parent.output, parent.cost]
            Cell {
                required property var modelData
                required property int index
                text: table.narrow && !parent.heading && index < 2
                      ? modelData + (index === 0 ? " in" : " out") : modelData
                Layout.fillWidth: table.narrow
                Layout.preferredWidth: index === 2 ? 110 : 84
                Layout.maximumWidth: table.narrow ? -1 : Layout.preferredWidth
                font.bold: parent.bold
                font.pixelSize: parent.heading ? 14 : 16
            }
        }
    }

    Row_ {
        visible: !table.narrow
        heading: true
        name: "Model"
        input: "Input"
        output: "Output"
        cost: "Cost"
    }
    Repeater {
        model: table.usage.lines
        ColumnLayout {
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: 4
            StoryText {
                visible: parent.modelData.stage > 0 && (parent.index === 0
                         || table.usage.lines[parent.index - 1].stage !== parent.modelData.stage)
                text: parent.modelData.stage === 1 ? "Chapters 1\u20132" : "Chapters 3\u20134"
                font.pixelSize: 16
                font.bold: true
                color: AppStyle.accent
                horizontalAlignment: Text.AlignLeft
            }
            Row_ {
                name: parent.modelData.role + " \u00B7 " + parent.modelData.model
                input: parent.modelData.input
                output: parent.modelData.output
                cost: parent.modelData.cost
            }
        }
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 2
        color: AppStyle.line
    }
    Row_ {
        bold: true
        name: table.usage.atLeast ? "Total, at least" : "Total"
        input: table.usage.input
        output: table.usage.output
        cost: table.usage.cost
    }
}
