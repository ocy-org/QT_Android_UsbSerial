import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    property var proto
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    contentWidth: availableWidth

    component SectionLabel: Label { color: "#666666"; font.pixelSize: 11 }
    component NetTile: Rectangle {
        property string name
        property string val
        property color valColor: "#1565C0"
        property bool alert: false
        Layout.fillWidth: true
        Layout.preferredHeight: 44
        radius: 3
        color: "#f5f5f5"
        border.color: alert ? "#D32F2F" : "#e0e0e0"
        border.width: alert ? 2 : 1
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 6
            spacing: 1
            Text { text: parent.parent.name; color: "#888888"; font.pixelSize: 10 }
            Text { text: parent.parent.val; color: parent.parent.valColor; font.pixelSize: 14; font.bold: true }
        }
    }

    ColumnLayout {
        width: page.contentWidth
        spacing: 8
        SectionLabel { text: "遥测数据（串口/网络统一解析）" }
        GridLayout {
            Layout.fillWidth: true
            columns: page.width > page.height ? 4 : 2
            columnSpacing: 8
            rowSpacing: 8
            NetTile { name: "深度";     val: page.proto.depth.toFixed(2) + " m";       valColor: "#1565C0" }
            NetTile { name: "温度";     val: page.proto.temperature.toFixed(1) + " ℃"; valColor: "#1565C0" }
            NetTile { name: "横滚";     val: page.proto.roll.toFixed(1) + " °";        valColor: "#2E7D32" }
            NetTile { name: "俯仰";     val: page.proto.pitch.toFixed(1) + " °";       valColor: "#2E7D32" }
            NetTile { name: "艏向";     val: page.proto.yaw.toFixed(1) + " °";         valColor: "#2E7D32" }
            NetTile { name: "电压";     val: page.proto.voltage.toFixed(2) + " V";     valColor: "#6A1B9A" }
            NetTile { name: "声呐距离"; val: page.proto.sonarDist.toFixed(2) + " m";    valColor: "#00695C" }
            NetTile {
                name: "漏水"
                val: page.proto.leak === 1 ? "⚠ 漏水" : "正常"
                valColor: page.proto.leak === 1 ? "#D32F2F" : "#2E7D32"
                alert: page.proto.leak === 1
            }
        }
        Text {
            Layout.fillWidth: true
            color: "#555555"
            font.pixelSize: 11
            text: "好帧: " + page.proto.framesOk + "  坏帧: " + page.proto.framesBadCrc +
                  "  字节: " + page.proto.rxBytes
        }
        Text {
            Layout.fillWidth: true
            color: "#888888"
            font.pixelSize: 10
            elide: Text.ElideMiddle
            text: "最近帧: " + page.proto.lastFrameHex
        }
    }
}
