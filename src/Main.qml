import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: win
    width: 1120
    height: 780
    minimumWidth: 940
    minimumHeight: 640
    visible: true
    title: qsTr("Matix")
    color: "#0E0C0E"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false

    function roleLabel(key) {
        switch (key) {
        case "primary": return qsTr("Primary")
        case "primaryHover": return qsTr("Primary hover")
        case "onPrimary": return qsTr("Text on primary")
        case "secondary": return qsTr("Secondary")
        case "accent": return qsTr("Accent")
        case "background": return qsTr("Background")
        case "surface": return qsTr("Surface")
        case "border": return qsTr("Border")
        case "text": return qsTr("Text")
        case "textMuted": return qsTr("Muted text")
        case "success": return qsTr("Success")
        case "warning": return qsTr("Warning")
        case "error": return qsTr("Error")
        case "info": return qsTr("Info")
        default: return key
        }
    }

    function roleDataFor(key) {
        for (var i = 0; i < backend.roles.length; ++i)
            if (backend.roles[i].key === key)
                return backend.roles[i]
        return ({ hex: "#808080", rgb: "128, 128, 128", foreground: "#FFFFFF", overridden: false })
    }

    Shortcut { sequence: "Ctrl+O"; context: Qt.ApplicationShortcut; onActivated: openDialog.open() }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; onActivated: { if (backend.hasImage) saveDialog.open() } }
    Shortcut { sequence: "T"; context: Qt.ApplicationShortcut; onActivated: backend.darkMode = !backend.darkMode }
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: Qt.quit() }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.helpVisible)
                win.helpVisible = false
            else
                Qt.quit()
        }
    }

    DropArea {
        anchors.fill: parent
        onDropped: function(drop) {
            if (drop.hasUrls && drop.urls.length > 0)
                backend.loadImage(drop.urls[0].toString())
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            // ---- Header ----
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                RowLayout {
                    spacing: 8
                    Image {
                        source: "qrc:/matix.svg"
                        sourceSize.width: 26
                        sourceSize.height: 26
                        Layout.preferredWidth: 26
                        Layout.preferredHeight: 26
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }
                    Text {
                        text: qsTr("Matix")
                        color: "#FFFFFF"
                        font.pixelSize: 18
                        font.bold: true
                    }
                }

                Button {
                    text: qsTr("Open image")
                    font.pixelSize: 12
                    font.capitalization: Font.MixedCase
                    Material.roundedScale: theme.radius
                    onClicked: openDialog.open()
                }

                Text {
                    Layout.maximumWidth: 200
                    visible: backend.hasImage
                    text: backend.imageName
                    color: "#8F8A98"
                    font.pixelSize: 11
                    elide: Text.ElideMiddle
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    visible: backend.statusMessage.length > 0
                    Layout.preferredHeight: 28
                    Layout.maximumWidth: 320
                    implicitWidth: Math.min(statusText.implicitWidth + 24, 320)
                    radius: Math.min(14, theme.radius)
                    color: "#211E23"
                    border.color: theme.accent
                    border.width: 1

                    Text {
                        id: statusText
                        anchors.centerIn: parent
                        width: Math.min(implicitWidth, 296)
                        text: backend.statusMessage
                        color: "#E2DEE5"
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }

                Button {
                    text: qsTr("Light")
                    font.pixelSize: 11
                    font.capitalization: Font.MixedCase
                    highlighted: !backend.darkMode
                    Material.roundedScale: theme.radius
                    onClicked: backend.darkMode = false
                }
                Button {
                    text: qsTr("Dark")
                    font.pixelSize: 11
                    font.capitalization: Font.MixedCase
                    highlighted: backend.darkMode
                    Material.roundedScale: theme.radius
                    onClicked: backend.darkMode = true
                }

                Button {
                    text: qsTr("Copy CSS")
                    font.pixelSize: 12
                    font.capitalization: Font.MixedCase
                    enabled: backend.hasImage
                    Material.roundedScale: theme.radius
                    onClicked: backend.copyCss()
                }

                Button {
                    text: qsTr("Export PDF")
                    font.pixelSize: 12
                    font.capitalization: Font.MixedCase
                    highlighted: true
                    enabled: backend.hasImage
                    Material.roundedScale: theme.radius
                    onClicked: saveDialog.open()
                }

                Button {
                    text: "?"
                    Material.roundedScale: theme.radius
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Keyboard shortcuts")
                    onClicked: win.helpVisible = !win.helpVisible
                }
            }

            // ---- Body ----
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 14

                // Left column: logo preview + detected colors
                ColumnLayout {
                    Layout.preferredWidth: 356
                    Layout.minimumWidth: 300
                    Layout.maximumWidth: 356
                    Layout.fillHeight: true
                    spacing: 10

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 230
                        radius: 12
                        color: "#15131A"
                        border.color: "#2B2831"
                        border.width: 1

                        Image {
                            anchors.fill: parent
                            anchors.margins: 14
                            source: backend.hasImage ? backend.imageUrl : ""
                            fillMode: Image.PreserveAspectFit
                            visible: backend.hasImage
                            cache: false
                            smooth: true
                            mipmap: true
                        }

                        ColumnLayout {
                            visible: !backend.hasImage
                            anchors.centerIn: parent
                            spacing: 8

                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter
                                width: 42
                                height: 42
                                radius: 21
                                color: "#26222D"
                                border.color: theme.accent
                                border.width: 1
                                Text {
                                    anchors.centerIn: parent
                                    text: "+"
                                    color: theme.accent
                                    font.pixelSize: 22
                                }
                            }
                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: qsTr("Drop your logo or an image here")
                                color: "#E6E1EA"
                                font.pixelSize: 12
                            }
                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: qsTr("or use Open image (Ctrl+O)")
                                color: "#8F8A98"
                                font.pixelSize: 10
                            }
                        }
                    }

                    RowLayout {
                        visible: backend.hasImage
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            text: qsTr("Detected colors")
                            color: "#FFFFFF"
                            font.pixelSize: 13
                            font.bold: true
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            visible: backend.hasImage && backend.selectedRole !== ""
                            Layout.maximumWidth: 190
                            text: backend.selectedRole !== "" ? qsTr("Assign to: %1").arg(win.roleLabel(backend.selectedRole)) : ""
                            color: theme.accent
                            font.pixelSize: 10
                            elide: Text.ElideRight
                        }
                    }

                    Text {
                        visible: backend.hasImage
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: qsTr("Select a palette role, then click a detected color or pick a custom one to adjust it.")
                        color: "#8F8A98"
                        font.pixelSize: 10
                    }

                    Flow {
                        visible: backend.hasImage
                        Layout.fillWidth: true
                        spacing: 8

                        Repeater {
                            model: backend.sourceColors
                            delegate: Rectangle {
                                width: 82
                                height: 66
                                radius: 8
                                color: chipArea.containsMouse ? "#211D28" : "#17151B"
                                border.width: 1
                                border.color: "#2B2831"

                                Rectangle {
                                    x: 4
                                    y: 4
                                    width: parent.width - 8
                                    height: 34
                                    radius: 5
                                    color: modelData.hex
                                    border.width: 1
                                    border.color: "#3B3742"
                                }

                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: 42
                                    text: modelData.hex
                                    color: "#E6E1EA"
                                    font.family: "monospace"
                                    font.pixelSize: 10
                                    font.bold: true
                                }

                                MouseArea {
                                    id: chipArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: backend.assignRole(backend.selectedRole, modelData.hex)
                                }

                                ToolTip.visible: chipArea.containsMouse
                                ToolTip.text: modelData.share + "% · " + qsTr("Click to assign to %1").arg(backend.selectedRole !== "" ? win.roleLabel(backend.selectedRole) : qsTr("the selected role"))
                            }
                        }
                    }

                    RowLayout {
                        visible: backend.hasImage
                        Layout.fillWidth: true
                        spacing: 8

                        Button {
                            text: qsTr("Custom color…")
                            font.pixelSize: 11
                            font.capitalization: Font.MixedCase
                            enabled: backend.hasImage && backend.selectedRole !== ""
                            Material.roundedScale: theme.radius
                            onClicked: {
                                const data = win.roleDataFor(backend.selectedRole)
                                colorDialog.selectedColor = data.hex
                                colorDialog.open()
                            }
                        }
                        Button {
                            text: qsTr("Reset role")
                            font.pixelSize: 11
                            font.capitalization: Font.MixedCase
                            enabled: backend.hasImage && backend.overriddenRoles.indexOf(backend.selectedRole) >= 0
                            Material.roundedScale: theme.radius
                            onClicked: backend.resetRole(backend.selectedRole)
                        }
                        Item { Layout.fillWidth: true }
                    }

                    Item { Layout.fillHeight: true }
                }

                // Right panel: generated palette with roles
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 12
                    color: "#121015"
                    border.color: "#2B2831"
                    border.width: 1

                    ColumnLayout {
                        visible: !backend.hasImage
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 80, 430)
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Open an image to generate a palette")
                            color: "#FFFFFF"
                            font.pixelSize: 16
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Choose a logo or image to extract its colors and build a palette with ready-to-use roles for web, Moodle, PDF and graphic design.")
                            color: "#8F8A98"
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignHCenter
                            lineHeight: 1.25
                        }
                        Button {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Open image")
                            font.pixelSize: 12
                            font.capitalization: Font.MixedCase
                            highlighted: true
                            Material.roundedScale: theme.radius
                            onClicked: openDialog.open()
                        }
                    }

                    ColumnLayout {
                        visible: backend.hasImage
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Text {
                                text: qsTr("Generated palette")
                                color: "#FFFFFF"
                                font.pixelSize: 14
                                font.bold: true
                            }
                            Text {
                                text: "· " + (backend.darkMode ? qsTr("Dark") : qsTr("Light"))
                                color: "#8F8A98"
                                font.pixelSize: 11
                            }
                            Item { Layout.fillWidth: true }
                            Button {
                                text: qsTr("Reset all")
                                font.pixelSize: 11
                                font.capitalization: Font.MixedCase
                                enabled: backend.overriddenRoles.length > 0
                                Material.roundedScale: theme.radius
                                onClicked: backend.resetAll()
                            }
                        }

                        ScrollView {
                            id: rolesScroll
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentWidth: availableWidth
                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                            GridLayout {
                                width: rolesScroll.availableWidth
                                columns: 2
                                columnSpacing: 12
                                rowSpacing: 8

                                Repeater {
                                    model: backend.roles
                                    delegate: RoleCard {
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 300
                                        Layout.preferredHeight: 76
                                        roleData: modelData
                                        label: win.roleLabel(modelData.key)
                                        selected: backend.selectedRole === modelData.key
                                        accentColor: theme.accent
                                        onClicked: backend.selectedRole = modelData.key
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ---- Dialogs ----
    FileDialog {
        id: openDialog
        title: qsTr("Open image")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.webp *.svg *.bmp *.gif)"), qsTr("All files (*)")]
        onAccepted: backend.loadImage(selectedFile.toString())
    }

    FileDialog {
        id: saveDialog
        title: qsTr("Export palette as PDF")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "pdf"
        nameFilters: ["PDF (*.pdf)"]
        onAccepted: backend.exportPdf(selectedFile.toString())
    }

    ColorDialog {
        id: colorDialog
        title: qsTr("Pick a color")
        onAccepted: backend.assignRole(backend.selectedRole, selectedColor.toString())
    }

    // ---- Keyboard shortcuts overlay ----
    Rectangle {
        visible: win.helpVisible
        anchors.fill: parent
        z: 100
        color: "#CC0E0C0E"

        MouseArea {
            anchors.fill: parent
            onClicked: win.helpVisible = false
        }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 48, 460)
            height: helpColumn.implicitHeight + 40
            radius: 12
            color: "#1A171F"
            border.color: theme.accent
            border.width: 1

            ColumnLayout {
                id: helpColumn
                anchors.fill: parent
                anchors.margins: 20
                spacing: 8

                Text {
                    text: qsTr("Keyboard shortcuts")
                    color: "#FFFFFF"
                    font.pixelSize: 15
                    font.bold: true
                }

                Repeater {
                    model: [
                        { keys: "Ctrl+O", action: qsTr("Open image") },
                        { keys: "Ctrl+E", action: qsTr("Export PDF") },
                        { keys: "T", action: qsTr("Toggle light/dark theme") },
                        { keys: "?", action: qsTr("Toggle this help") },
                        { keys: "Q / Esc", action: qsTr("Quit") }
                    ]
                    delegate: RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Text {
                            Layout.preferredWidth: 80
                            text: modelData.keys
                            color: theme.accent
                            font.family: "monospace"
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Text {
                            Layout.fillWidth: true
                            text: modelData.action
                            color: "#E6E1EA"
                            font.pixelSize: 11
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: qsTr("Select a palette role, then click a detected color or pick a custom one to adjust it.")
                    color: "#8F8A98"
                    font.pixelSize: 10
                }

                Button {
                    Layout.alignment: Qt.AlignRight
                    text: qsTr("Close")
                    font.pixelSize: 11
                    font.capitalization: Font.MixedCase
                    Material.roundedScale: theme.radius
                    onClicked: win.helpVisible = false
                }
            }
        }
    }
}
