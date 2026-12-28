import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: page
    spacing: 6

    // ── 依赖注入 ──
    property var proto
    property var serial
    property var network
    property var logRun
    property var logNet
    property string rxHex
    property string runLog
    property string netLog

    // wsAddr/mqttAddr 归本页管，心跳更新走 applyDiscoveredIp()
    property string wsAddr: "ws://192.168.10.11:8000/ws/sensor-data"
    property string mqttAddr: "192.168.10.11"

    function syncNetAddr() {
        netAddr.text = netModeCombo.currentIndex === 0 ? page.wsAddr : page.mqttAddr
    }
    function applyDiscoveredIp(ip) {
        var m1 = page.wsAddr.match(/(\d+\.\d+\.\d+\.\d+)/)
        if (m1) page.wsAddr = page.wsAddr.replace(m1[1], ip)
        var m2 = page.mqttAddr.match(/(\d+\.\d+\.\d+\.\d+)/)
        if (m2) page.mqttAddr = page.mqttAddr.replace(m2[1], ip)
        syncNetAddr()
    }

    // ── 本页组件 ──
    component ThemedButton: Button {
        background: Rectangle {
            radius: 3
            color: !parent.enabled ? "#cfcfcf" : parent.pressed ? "#263238" : "#37474f"
        }
        contentItem: Text {
            text: parent.text
            color: parent.enabled ? "#ffffff" : "#999999"
            font.pixelSize: 11
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }
    component SectionLabel: Label { color: "#666666"; font.pixelSize: 11 }
    component ThemedField: TextField {
        color: "#333333"
        font.pixelSize: 11
        topPadding: 4; bottomPadding: 4; leftPadding: 8; rightPadding: 8
        background: Rectangle {
            radius: 3
            border.color: parent.activeFocus ? "#1976d2" : "#cccccc"
            border.width: 1
        }
    }
    component LogView: TextArea {
        readOnly: true
        color: "#37474f"
        font.pixelSize: 12
        font.family: "monospace"
        wrapMode: Text.Wrap
        topPadding: 6; bottomPadding: 6; leftPadding: 8; rightPadding: 8
        textFormat: Text.PlainText
        background: Rectangle { color: "#F5F7F8"; radius: 3; border.color: "#d0d0d0" }
    }
    component CompactGroup: GroupBox {
        background: Rectangle { border.color: "#cccccc"; radius: 3 }
        label: Label {
            x: 8; y: 2
            text: parent.title
            color: "#37474f"
            font.pixelSize: 11
            font.bold: true
        }
        topPadding: 14; bottomPadding: 6; leftPadding: 6; rightPadding: 6
    }

    // ── 上：串口通信配置（布局与原文件逐行一致，仅把裸 id 换成 page.xxx）──
    CompactGroup {
        title: "串口通信配置"
        Layout.fillWidth: true
        Layout.fillHeight: true
        ColumnLayout {
            width: parent.width
            height: Math.max(10, parent.height - 10)
            spacing: 4
            RowLayout {
                spacing: 6
                ThemedButton {
                    text: "刷新设备"
                    Layout.preferredHeight: 32; Layout.preferredWidth: 76
                    onClicked: {
                        page.serial.refreshDevices()
                        page.logRun("已刷新，找到 " + page.serial.deviceList.length + " 个设备")
                    }
                }
                ThemedButton {
                    text: page.serial.connected ? "关闭串口" : "打开串口"
                    enabled: page.serial.connected || page.serial.selectedDevice !== ""
                    Layout.preferredHeight: 32; Layout.preferredWidth: 76
                    onClicked: {
                        if (page.serial.connected) page.serial.closePort()
                        else { page.proto.reset(); page.serial.openPort(page.serial.selectedDevice, 115200) }
                    }
                }
                ThemedButton {
                    text: "清空接收"
                    Layout.preferredHeight: 32; Layout.preferredWidth: 76
                    onClicked: rxArea.clear()
                }
                Item { Layout.fillWidth: true }
            }
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: page.serial.deviceList.length > 0
                        ? 30 * Math.min(page.serial.deviceList.length, 2) : 0
                visible: page.serial.deviceList.length > 0
                model: page.serial.deviceList
                clip: true
                delegate: Rectangle {
                    width: ListView.view.width
                    height: 30
                    color: page.serial.selectedDevice === modelData ? "#e8f5e9" : "#f5f5f5"
                    radius: 3
                    border.color: page.serial.selectedDevice === modelData ? "#66bb6a" : "#dddddd"
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left; anchors.margins: 8
                        text: modelData
                        color: page.serial.selectedDevice === modelData ? "#2e7d32" : "#333333"
                        font.pixelSize: 11
                    }
                    MouseArea { anchors.fill: parent; onClicked: page.serial.selectedDevice = modelData }
                }
            }
            SectionLabel { text: "原始接收 (HEX)" }
            TextArea {
                id: rxArea
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 80
                readOnly: true
                color: "#333333"
                font.pixelSize: 11
                font.family: "monospace"
                wrapMode: Text.Wrap
                text: page.rxHex
                background: Rectangle { color: "#fafafa"; radius: 3; border.color: "#dddddd" }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                ThemedField {
                    id: txField
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    placeholderText: "HEX指令（不含CRC尾）: A5 5A 02 01"
                    enabled: page.serial.connected
                }
                ThemedButton {
                    text: "发送"
                    enabled: page.serial.connected
                    Layout.preferredHeight: 32; Layout.preferredWidth: 64
                    onClicked: {
                        var bytes = page.proto.hexToBytes(txField.text)
                        if (bytes.length < 4) {
                            page.serial.lastError = "指令至少需要 帧头2B+长度+命令字"
                            return
                        }
                        var calc = page.proto.crc16(bytes, 2, bytes.length - 2)
                        bytes.push(calc & 0xFF, (calc >> 8) & 0xFF)
                        var hexStr = page.proto.toHex(bytes)
                        if (!page.serial.write(hexStr))
                            page.serial.lastError = "发送失败（串口可能已断开）"
                        else
                            page.logRun("已发送: " + hexStr)
                    }
                }
            }
        }
    }

    // ── 中：网络通信设置 ──
    CompactGroup {
        title: "网络通信设置"
        Layout.fillWidth: true
        Layout.preferredHeight: 300
        ColumnLayout {
            width: parent.width
            height: Math.max(10, parent.height - 10)
            spacing: 6
            RowLayout {
                spacing: 6
                SectionLabel { text: "协议" }
                ComboBox {
                    id: netModeCombo
                    model: ["WebSocket", "MQTT"]
                    Layout.preferredWidth: 170
                    Layout.preferredHeight: 32
                    font.pixelSize: 12
                    onCurrentIndexChanged: page.syncNetAddr()
                }
            }
            RowLayout {
                spacing: 6
                Rectangle {
                    Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 5
                    color: page.network.serverOnline ? "#4CAF50" : "#BDBDBD"
                }
                Label {
                    text: page.network.serverOnline
                          ? ("服务端IP: " + (page.wsAddr.match(/(\d+\.\d+\.\d+\.\d+)/) ? page.wsAddr.match(/(\d+\.\d+\.\d+\.\d+)/)[1] : "未知"))
                          : "下位机离线（等待心跳广播...）"
                    color: page.network.serverOnline ? "#2E7D32" : "#9E9E9E"
                    font.pixelSize: 11
                }
                Item { Layout.fillWidth: true }
            }
            RowLayout {
                spacing: 6
                SectionLabel { text: "地址" }
                ThemedField {
                    id: netAddr
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    text: page.wsAddr
                    onTextEdited: {
                        if (netModeCombo.currentIndex === 0) page.wsAddr = text
                        else page.mqttAddr = text
                    }
                }
            }
            RowLayout {
                spacing: 6
                ThemedButton {
                    text: "连接"
                    enabled: !page.network.connected
                    Layout.preferredHeight: 32; Layout.preferredWidth: 64
                    onClicked: {
                        netLogView.clear()
                        page.network.connectTo(netModeCombo.currentText, netAddr.text)
                        page.logNet("正在以 " + netModeCombo.currentText + " 连接 " + netAddr.text)
                    }
                }
                ThemedButton {
                    text: "断开"
                    enabled: page.network.connected
                    Layout.preferredHeight: 32; Layout.preferredWidth: 64
                    onClicked: page.network.disconnectAll()
                }
                Item { Layout.fillWidth: true }
            }
            SectionLabel { text: "网络日志" }
            LogView {
                id: netLogView
                Layout.fillWidth: true
                Layout.fillHeight: true
                text: page.netLog
            }
        }
    }

    // ── 下：运行日志 ──
    CompactGroup {
        title: "运行日志"
        Layout.fillWidth: true
        Layout.preferredHeight: 200
        LogView {
            width: parent.width
            height: Math.max(10, parent.height - 10)
            text: page.runLog
        }
    }
}
