import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LittleTales.Backend

// Makes or changes one of the parent's themes
PageFrame {
    id: form
    property var theme: null  // As in Story.ownThemes; null for a new one
    signal saved()
    signal cancelled()

    property string mood: theme ? theme.mood : "gentle"
    property string picture: theme ? theme.picture : "leaf"
    property string error: ""

    // Offered for a new theme. They describe places and things, not people: a
    // story has only the child and one friend.
    readonly property var examples: [
        { name: "Nani's Village", mood: "gentle", picture: "leaf",
          setting: "A small village with a well, a big neem tree and a slow brown cow" },
        { name: "Rainy Day", mood: "funny", picture: "boat",
          setting: "A wet street with puddles, paper boats and a jumping frog" },
        { name: "Mela Night", mood: "exciting", picture: "balloon",
          setting: "A bright fair with balloons, sweet jalebis and a little drum" }
    ]

    maxWidth: 560
    spacing: 5

    function fill(example) {
        name.text = example.name
        setting.text = example.setting
        mood = example.mood
        picture = example.picture
        error = ""
    }

    function save() {
        const result = Story.saveTheme({
            id: theme ? theme.id : 0, name: name.text, setting: setting.text,
            mood: mood, picture: picture
        })
        if (result.error) error = result.error
        else saved()
    }

    component Label: StoryText {
        color: AppStyle.accent
        font.pixelSize: 19
        horizontalAlignment: Text.AlignLeft
    }
    component Choice: BigButton {
        property bool chosen: false
        compact: true
        padding: 4
        implicitHeight: 42
        quiet: !chosen
        implicitWidth: Math.max(96, implicitContentWidth + 32)
        font.pixelSize: 20
    }
    component Box: Rectangle {
        property bool focused: false
        radius: 12
        color: AppStyle.paper
        border { width: focused ? 3 : 2; color: focused ? AppStyle.highlight : AppStyle.line }
    }
    readonly property color hint: Qt.rgba(AppStyle.text.r, AppStyle.text.g, AppStyle.text.b, 0.45)

    StoryText {
        text: form.theme ? "Edit theme" : "New theme"
        font.pixelSize: AppStyle.headingSize
        font.bold: true
    }

    Label {
        visible: !form.theme
        text: "Try an example"
    }
    Flow {
        visible: !form.theme
        Layout.fillWidth: true
        spacing: 8
        Repeater {
            model: form.examples
            Choice {
                text: modelData.name
                Accessible.name: "Use the example " + modelData.name
                onClicked: form.fill(modelData)
            }
        }
    }

    Label { text: "Name" }
    TextField {
        id: name
        objectName: "themeName"
        Layout.fillWidth: true
        implicitHeight: 44
        font.pixelSize: 20
        color: AppStyle.text
        text: form.theme ? form.theme.name : ""
        placeholderText: "Nani's Village"
        placeholderTextColor: form.hint
        maximumLength: 30
        Accessible.name: "Name"
        background: Box { focused: name.activeFocus }
        onTextEdited: form.error = ""
        onAccepted: form.save()
        Component.onCompleted: forceActiveFocus(Qt.TabFocusReason)
    }

    Label { text: "What is it like?" }
    TextArea {
        id: setting
        objectName: "themeSetting"
        Layout.fillWidth: true
        implicitHeight: Math.max(76, contentHeight + topPadding + bottomPadding,
                                 sample.implicitHeight + topPadding + bottomPadding)
        padding: 10
        font.pixelSize: 20
        wrapMode: TextEdit.Wrap
        color: AppStyle.text
        text: form.theme ? form.theme.setting : ""
        Accessible.name: "What is it like?"
        background: Box { focused: setting.activeFocus }
        // Qt's own placeholder cuts a long hint off; this one wraps
        StoryText {
            id: sample
            visible: setting.length === 0
            x: setting.leftPadding
            y: setting.topPadding
            width: setting.width - setting.leftPadding - setting.rightPadding
            text: "A small village with a well, a big neem tree and a slow brown cow"
            color: form.hint
            font.pixelSize: 20
            horizontalAlignment: Text.AlignLeft
        }
        // Tab moves on, as in a one-line field
        // Asked at the time of the key press: the chips after it come later
        Keys.onTabPressed: nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason)
        Keys.onBacktabPressed: name.forceActiveFocus(Qt.BacktabFocusReason)
        Keys.onReturnPressed: form.save()
        onTextChanged: {
            form.error = ""
            if (length > 150) remove(150, length)
        }
    }
    StoryText {
        text: "Describe the place and what is in it. " + setting.length + " / 150"
        font.pixelSize: 16
        horizontalAlignment: Text.AlignLeft
    }

    Label { text: "Mood" }
    Flow {
        Layout.fillWidth: true
        spacing: 8
        Repeater {
            model: ["gentle", "funny", "exciting"]
            Choice {
                text: modelData.charAt(0).toUpperCase() + modelData.slice(1)
                chosen: form.mood === modelData
                Accessible.checkable: true
                Accessible.checked: chosen
                onClicked: form.mood = modelData
            }
        }
    }

    Label { text: "Picture" }
    Flow {
        Layout.fillWidth: true
        spacing: 8
        Repeater {
            model: ["leaf", "boat", "balloon", "song", "gift", "star"]
            EnterButton {
                id: option
                readonly property bool chosen: form.picture === modelData
                objectName: "Picture " + modelData
                implicitWidth: 68
                implicitHeight: 46
                padding: 6
                Accessible.name: objectName
                Accessible.checkable: true
                Accessible.checked: chosen
                onClicked: form.picture = modelData
                contentItem: Image {
                    source: "scenes/" + modelData + ".svg"
                    sourceSize: Qt.size(112, 88)
                    fillMode: Image.PreserveAspectFit
                }
                background: Rectangle {
                    radius: 14
                    color: AppStyle.paper
                    border.width: option.chosen || option.visualFocus ? 3 : 2
                    border.color: option.chosen ? AppStyle.highlight
                                  : option.visualFocus ? AppStyle.text : AppStyle.line
                }
            }
        }
    }

    footer: ColumnLayout {
        Layout.alignment: Qt.AlignHCenter
        StoryText {
            visible: form.error !== ""
            text: form.error
            Layout.preferredWidth: Math.min(520, form.width - 32)
            font.pixelSize: 19
            color: AppStyle.accent
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 16
            BigButton {
                quiet: true
                compact: true
                text: "Cancel"
                onClicked: form.cancelled()
            }
            BigButton {
                compact: true
                text: "Save theme"
                onClicked: form.save()
            }
        }
    }
}
