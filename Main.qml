﻿import QtQuick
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

    // 网络 JSON 有效消息计数
    property int goodFramesNet: 0

    // ── C++ 类型实例 ──
    SerialManager { id: serial }
    NetworkManager { id: network }
    SonarLink { id: sonarLink }
    SelfTestSource { id: selfTest }

    // ═══════ 二进制工控协议解析器 ═══════
    QtObject {
        id: proto

        // ── 状态属性（StatusPage 绑定这些）──
        property int depth: 0        // cm
        property int heading: 0      // 0.1°
        property int pitch: 0        // 0.1°
        property int roll: 0         // 0.1°
        property int temp: 0         // 0.1℃
        property int voltage: 0      // 0.01V
        property int current: 0      // 0.01A
        property int thrusterFb: 0
        property int leak: 0
        property real sonarDist: 0   // m

        // ── 解析统计 ──
        property int goodFrames: 0
        property int badFrames: 0
        property int byteCount: 0
        property string lastFrameInfo: ""

        // ── 声呐距离别名 ──
        readonly property real sonarM: sonarDist
        readonly property real sonarRange: sonarDist
        property string lastCmdAck: ""

        // ── 解析状态机 ──
        property int stage: 0        // 0=找A5 1=找5A 2=收LEN 3=收BODY
        property int bodyLen: 0
        property var body: []

        function reset() { stage = 0; bodyLen = 0; body = [] }

        function crc16(bytes) {
            var crc = 0xFFFF
            for (var i = 0; i < bytes.length; ++i) {
                crc ^= bytes[i]
                for (var b = 0; b < 8; ++b)
                    crc = (crc & 1) ? ((crc >> 1) ^ 0xA001) : (crc >> 1)
            }
            return crc & 0xFFFF
        }

        function toHex(bytes) {
            var s = ""
            for (var i = 0; i < bytes.length; ++i) {
                var h = bytes[i].toString(16).toUpperCase()
                if (h.length < 2) h = "0" + h
                s += h + (i < bytes.length - 1 ? " " : "")
            }
            return s
        }

        function u16le(b, off) { return b[off] | (b[off + 1] << 8) }
        function i16le(b, off) {
            var v = u16le(b, off); return v >= 0x8000 ? v - 0x10000 : v
        }

        function decode(cmd, p) {
            if ((cmd === 0x02 || cmd === 0x01) && p.length >= 17) {
                depth = i16le(p, 0)
                temp = i16le(p, 2)
                roll = i16le(p, 4)
                pitch = i16le(p, 6)
                current = i16le(p, 8)
                voltage = u16le(p, 10)
                leak = p[12]
                heading = u16le(p, 13)
                sonarDist = u16le(p, 15) / 100.0
            } else if (cmd === 0x03 && p.length >= 2) {
                var n = p[0]
                var beams = []
                for (var i = 0; i < n && 2 + i < p.length; ++i)
                    beams.push(p[2 + i] * 0.1)
                if (beams.length > 0)
                    sonarPage.addWaterfallFrame(beams)
            }
        }

        function finishFrame() {
            var cmd = body[0]
            var payload = body.slice(1, 1 + bodyLen)
            var crcRecv = body[1 + bodyLen] | (body[2 + bodyLen] << 8)

            var ranges = [
                ["CMD+PAYLOAD", body.slice(0, 1 + bodyLen)],
                ["LEN+CMD+PAYLOAD", [bodyLen, cmd].concat(payload)],
                ["PAYLOAD", payload]
            ]
            var ok = false
            for (var i = 0; i < ranges.length; ++i) {
                if (crc16(ranges[i][1]) === crcRecv) {
                    ok = true
                    if (i !== 0) console.log("CRC覆盖范围:", ranges[i][0])
                    break
                }
            }

            if (ok) {
                goodFrames++
                lastFrameInfo = "cmd=0x" + cmd.toString(16) + " len=" + bodyLen + " " + new Date().toLocaleTimeString()
                decode(cmd, payload)
            } else {
                badFrames++
                lastFrameInfo = "CRC失败 cmd=0x" + cmd.toString(16)
                console.log("CRC校验失败 recv=0x" + crcRecv.toString(16) + " cmd=0x" + cmd.toString(16))
            }
            reset()
        }

        function feedByte(b) {
            byteCount++
            if (stage === 0) {
                if (b === 0xA5) stage = 1
            } else if (stage === 1) {
                if (b === 0x5A) stage = 2
                else stage = (b === 0xA5) ? 1 : 0
            } else if (stage === 2) {
                bodyLen = b
                body = []
                stage = 3
            } else {
                body.push(b)
                if (body.length >= bodyLen + 3) finishFrame()
            }
        }

        function feedHex(hexText) {
            var parts = hexText.trim().split(/\s+/)
            for (var i = 0; i < parts.length; ++i) {
                if (parts[i].length < 2) continue
                var v = parseInt(parts[i], 16)
                if (!isNaN(v)) feedByte(v)
            }
        }
    }

    // ═══════ 网络 JSON 解析（WebSocket/MQTT 共用）══════
    function handleNetJson(text) {
        var doc
        try { doc = JSON.parse(text) } catch (e) {
            logNet("JSON解析失败: " + text.substring(0, 80))
            return
        }
        if (doc.type === "sensor_server") return   // 过滤UDP心跳

        var s = (doc.payload !== undefined && doc.payload.sensors !== undefined) ? doc.payload.sensors : doc
        if (s["深度"] !== undefined) proto.depth = Math.round(s["深度"] * 100)
        if (s["温度"] !== undefined) proto.temp = Math.round(s["温度"] * 10)
        if (s["横滚"] !== undefined) proto.roll = Math.round(s["横滚"] * 10)
        if (s["俯仰"] !== undefined) proto.pitch = Math.round(s["俯仰"] * 10)
        if (s["电压"] !== undefined) proto.voltage = Math.round(s["电压"] * 100)
        if (s["漏水"] !== undefined) proto.leak = s["漏水"] ? 1 : 0
        if (s["艏向"] !== undefined) proto.heading = Math.round(s["艏向"] * 10)
        if (s["罗盘"] !== undefined && s["艏向"] === undefined) proto.heading = Math.round(s["罗盘"] * 10)
        if (s["声呐距离"] !== undefined) proto.sonarDist = s["声呐距离"]

        goodFrames++
        proto.lastFrameInfo = "JSON遥测 " + new Date().toLocaleTimeString()
        logNet("websocket接收到遥测帧数据")
    }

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
                model: ["通信管理", "状态监测", "声纳点云", "流媒体预览"]
                TabButton {
                    text: modelData
                    width: text.length > 4 ? 88 : 68
                    height: 24
                    background: Rectangle {
                        radius: 3
                        color: parent.checked ? "#263238" : (parent.hovered ? "#455a64" : "#37474f")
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
            StreamPlayerView {
                id: streamPage
                Layout.fillWidth: true; Layout.fillHeight: true
                active: menuBar.currentIndex === 3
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
        function onDataReceived(hex) {
            rxHexText = hex
            proto.feedHex(hex)
        }
        function onConnectedChanged() {
            logRun(serial.connected ? "串口已打开" : "串口已关闭")
        }
        function onErrorChanged() {
            if (serial.lastError !== "") logRun("串口错误: " + serial.lastError)
        }
    }

    // ═══════ 网络（WebSocket/MQTT）信号 ═══════
    Connections {
        target: network
        function onDataReceived(msg) {
            handleNetJson(msg)
        }
        function onConnectedChanged() {
            logNet(network.connected ? "网络已连接" : "网络已断开")
        }

        function onServerOnlineChanged() {
            if (network.serverOnline)
                logNet("服务端在线(UDP心跳): " + (serverIp() !== "" ? serverIp() : "未知IP"))
            else
                logNet("服务端离线（心跳超时）")
        }

        //   之前这个信号没人处理，applyDiscoveredIp 从未被调用，IP 永远是默认的 .11
        function onDiscoveredUrlChanged() {
            var ip = serverIp()
            if (ip !== "") {
                commPage.applyDiscoveredIp(ip)
                logNet("发现服务端心跳，地址已同步: " + ip)
            }
        }
        function onErrorChanged() {
            if (network.lastError !== "") logNet("网络错误: " + network.lastError)
        }
    }

    //   IP已在地址栏中则无操作（幂等），防止遗漏
    Timer {
        interval: 1000
        running: true
        repeat: true
        onTriggered: {
            var ip = root.serverIp()
            if (ip !== "" && commPage.wsAddr.indexOf(ip) === -1)
                commPage.applyDiscoveredIp(ip)
        }
    }
}
