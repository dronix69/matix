import QtQuick
import QtQuick.Layouts

Rectangle {
    id: root

    property var roleData: ({})
    property string label: ""
    property bool selected: false
    property color accentColor: "#FFD60A"
    signal clicked()

    implicitWidth: 300
    implicitHeight: 76
    radius: 10
    color: selected ? "#1E1B24" : "#17151B"
    border.width: selected ? 2 : 1
    border.color: selected ? accentColor : "#2B2831"

    RowLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 12

        Rectangle {
            Layout.preferredWidth: 76
            Layout.preferredHeight: 58
            radius: 8
            color: root.roleData.hex || "#000000"
            border.width: 1
            border.color: "#3B3742"

            Text {
                anchors.centerIn: parent
                text: "Aa"
                color: root.roleData.foreground || "#FFFFFF"
                font.pixelSize: 18
                font.bold: true
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 1

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    Layout.fillWidth: true
                    text: root.label
                    color: "#FFFFFF"
                    font.pixelSize: 13
                    font.bold: true
                    elide: Text.ElideRight
                }

                Rectangle {
                    visible: root.roleData.overridden === true
                    implicitWidth: adjustedText.implicitWidth + 12
                    implicitHeight: 18
                    radius: 9
                    color: "#28232F"
                    border.width: 1
                    border.color: root.accentColor

                    Text {
                        id: adjustedText
                        anchors.centerIn: parent
                        text: qsTr("Adjusted")
                        color: "#E6E1EA"
                        font.pixelSize: 9
                    }
                }
            }

            Text {
                text: root.roleData.hex || ""
                color: "#ECE8F0"
                font.family: "monospace"
                font.pixelSize: 13
                font.bold: true
            }

            Text {
                text: "RGB " + (root.roleData.rgb || "")
                color: "#8F8A98"
                font.pixelSize: 10
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
