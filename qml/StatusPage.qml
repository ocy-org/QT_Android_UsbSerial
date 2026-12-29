import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtUsbSerial

Page {
    id: statusPage
    property var proto: null

    background: Rectangle { color: "#ffffff" }

    header: Item {
        width: statusPage.width
        height: 36
        Label {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 8
            text: "遥测数据（串口/网络统一解析）"
            font.pixelSize: 15
            color: "#333333"
        }
    }

    contentItem: ColumnLayout {
        spacing: 8

        GridLayout {
            columns: 2
            columnSpacing: 10
            rowSpacing: 8
            Layout.fillWidth: true

            component Card: Rectangle {
                property string label: ""
                property string value: "--"
                property color valueColor: "#1565c0"
                Layout.fillWidth: true
                Layout.preferredHeight: 68
                radius: 4
                color: "#f5f5f5"
                border.color: "#dddddd"
                Column {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4
                    Label {
                        text: parent.parent.label
                        font.pixelSize: 11; color: "#666666"
                    }
                    Label {
                        text: parent.parent.value
                        font.pixelSize: 20; font.bold: true
                        color: parent.parent.valueColor
                    }
                }
            }

            // proto.depth 单位 cm → 显示 m
            Card { label: "深度"; value: proto ? (proto.depth/100).toFixed(2) + " m" : "--" }
            // proto.temp 单位 0.1℃ → 显示 ℃
            Card { label: "温度"; value: proto ? (proto.temp/10).toFixed(1) + " ℃" : "--"
                    valueColor: "#e65100" }
            // proto.roll / proto.pitch 单位 0.1° → 显示 °
            Card { label: "横滚"; value: proto ? (proto.roll/10).toFixed(1) + " °" : "--"
                    valueColor: "#2e7d32" }
            Card { label: "俯仰"; value: proto ? (proto.pitch/10).toFixed(1) + " °" : "--"
                    valueColor: "#2e7d32" }
            // proto.heading 单位 0.1° → 显示 °
            Card { label: "艏向"; value: proto ? (proto.heading/10).toFixed(1) + " °" : "--"
                    valueColor: "#6a1b9a" }
            // proto.voltage 单位 0.01V → 显示 V
            Card { label: "电压"; value: proto ? (proto.voltage/100).toFixed(2) + " V" : "--"
                    valueColor: "#6a1b9a" }
            // proto.sonarDist 单位 m，直接显示
            Card { label: "声呐距离"; value: proto ? proto.sonarDist.toFixed(2) + " m" : "--"
                    valueColor: "#0277bd" }
            // proto.leak 0/1
            Card { label: "漏水";
                    value: proto ? (proto.leak === 1 ? "漏水!" : "正常") : "--"
                    valueColor: proto && proto.leak === 1 ? "#c62828" : "#2e7d32" }
        }

        // ── 解析统计（proto 中已定义并更新）──
        Label {
            Layout.fillWidth: true
            font.pixelSize: 12; color: "#555555"
            text: proto ? ("好帧: " + proto.goodFrames
                           + "   坏帧: " + proto.badFrames
                           + "   字节: " + proto.byteCount) : "--"
        }
        Label {
            Layout.fillWidth: true
            font.pixelSize: 12; color: "#555555"
            text: proto ? ("最近帧: " + proto.lastFrameInfo) : "最近帧: --"
            elide: Text.ElideRight
        }

        Item { Layout.fillHeight: true }
    }
}
