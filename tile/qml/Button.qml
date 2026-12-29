// SPDX-License-Identifier: MIT
import QtQuick 2.0

Rectangle {
    id: button
    property string label
    property color base
    property bool enabled: true
    signal tapped()

    width: 320
    height: 110
    radius: 12
    opacity: enabled ? 1.0 : 0.6
    color: area.pressed && enabled ? Qt.darker(base, 1.4) : base

    Text {
        anchors.centerIn: parent
        text: button.label
        color: "#ffffff"
        font.pixelSize: button.height * 0.36
    }
    MouseArea { id: area; anchors.fill: parent; onClicked: if (button.enabled) button.tapped() }
}
