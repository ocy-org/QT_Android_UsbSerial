import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtUsbSerial
import "qml"

Window {
    id: root
    width: 800
    height: 420
    visible: true
    color: "#ffffff"
    title: "水下机器人上位机"

    // ── 日志/回显缓冲（页面只读显示，Main 统一写入）──
    property string runLogText: ""
    property string netLogText: ""
    property string rxHexText: ""

    // ── C++ 类型实例 ──
    SerialManager   { id: serial }
    NetworkManager  { id: network }
    SonarLink       { id: sonarLink }
    SelfTestSource  { id: selfTest }

    // ── 二进制工控协议解析器（流式状态机）——内容与原文件完全一致，照搬 ──
    QtObject {
        id: proto
        // property ... / crc16 / toHex / hexToBytes / i16le / u16le
        // / decode / feedByte / feedHex / reset —— 全部原样复制，一行不改
    }

    // ── 网络JSON解析（与原文件一致，照搬）──
    function handleNetJson(text) { /* ……原样复制…… */ }

    function ts() { return "[" + new Date().toLocaleTimeString() + "] " }
    function logRun(msg) { runLogText = ts() + msg + "\n" + runLogText }
    function logNet(msg) { netLogText = ts() + msg + "\n" + netLogText }

    function serverIp() {
        if (network.discoveredUrl === "") return ""
        var m = network.discoveredUrl.match(/(\d+\.\d+\.\d+\.\d+)/)
        return m ? m[1] : ""
    }

    // ── 主布局 ──
    ColumnLayout {
        anchors.fill: parent
        spacing: 4

        // 错误横幅
        Rectangle {
            Layout.fillWidth: true
            visible: serial.lastError !== "" || network.lastError !== ""
            color: "#d32f2f"
            radius: 3
            height: visible ? 26 : 0
            Text {
                anchors.centerIn: parent
                width: parent.width - 10
                text: (serial.lastError !== "" ? "串口: " + serial.lastError + "  " : "")
                    + (network.lastError !== "" ? "网络: " + network.lastError : "")
                color: "white"; font.pixelSize: 11
                wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
            }
        }

        TabBar {
            id: menuBar
            Layout.preferredHeight: 28
            spacing: 4
            background: Rectangle { color: "transparent" }
            Repeater {
                model: ["通信管理", "状态监测", "声纳点云", "流媒体预览"]   // ★ 新增第4项
                TabButton {
                    text: modelData
                    width: text.length > 4 ? 88 : 68   // ★ 流媒体预览 5 字，稍宽
                    height: 24
                    background: Rectangle {
                        radius: 3
                        color: parent.checked ? "#263238"
                                             : (parent.hovered ? "#455a64" : "#37474f")
                    }
                    contentItem: Text {
                        text: parent.text; color: "#ffffff"; font.pixelSize: 10
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#e0e0e0"; Layout.topMargin: 4 }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: menuBar.currentIndex

            CommPage {
                id: commPage
                Layout.fillWidth: true; Layout.fillHeight: true
                proto: proto; serial: serial; network: network
                logRun: root.logRun; logNet: root.logNet
                rxHex: rxHexText; runLog: runLogText; netLog: netLogText
            }

            StatusPage {
                Layout.fillWidth: true; Layout.fillHeight: true
                proto: proto
            }

            SonarPage {
                id: sonarPage
                Layout.fillWidth: true; Layout.fillHeight: true
                selfTest: selfTest; sonarLink: sonarLink
                serverIpFn: root.serverIp
            }

            // ★ 新增：流媒体预览页（qml/StreamPlayerView.qml）
            StreamPlayerView {
                id: streamPage
                Layout.fillWidth: true; Layout.fillHeight: true
                active: menuBar.currentIndex === 3      // 切走时自动停止拉流
            }
        }
    }

    // ═══════ 声纳信号路由 ═══════
    Connections {
        target: selfTest
        function onFrameReady(column) {
            if (selfTest.running) sonarPage.addWaterfallFrame(column)
        }
    }

    // ═══════ 串口信号 ═══════
    Connections {
        target: serial
        function onDataReceived(hexText) {
            rxHexText = hexText.trim() + "\n" + rxHexText   // 最新在最上
            proto.feedHex(hexText)
        }
        function onStatusChanged() { logRun(serial.status) }
        function onConnectedChanged() {
            serial.lastError = ""
            logRun(serial.connected ? "串口已打开，解析器已复位" : "串口已关闭")
        }
    }

    // ═══════ 网络信号 ═══════
    Connections {
        target: network
        function onDataReceived(message) { handleNetJson(message) }
        function onStatusChanged() { logRun("[网络] " + network.status) }
        function onConnectedChanged() {
            logRun("[网络] " + (network.connected ? "已连接" : "已断开"))
        }
        function onDiscoveredUrlChanged() {
            logRun("[网络] 发现服务器地址更新: " + network.discoveredUrl)
            var ip = serverIp()
            if (ip !== "") {
                commPage.applyDiscoveredIp(ip)
                sonarLink.useServer(ip, 9001)
                streamPage.setDiscoveredIp(ip)          // ★ 自动填入视频页服务器IP
            }
        }
    }
}
