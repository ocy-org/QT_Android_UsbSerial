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

    // ═══════ 二进制工控协议解析器（流式状态机） ═══════
    // 帧格式: AA 55 | LEN(1) | CMD(1) | PAYLOAD(LEN) | CRC16(2, Modbus, 低字节在前)
    QtObject {
        id: proto

        // ── 状态属性（StatusPage 绑定这些）──
        property int depth: 0            // 深度 cm
        property int heading: 0          // 航向 0.1°
        property int pitch: 0            // 俯仰 0.1°
        property int roll: 0             // 横滚 0.1°
        property int temp: 0             // 温度 0.1℃
        property int voltage: 0          // 电压 0.01V
        property int current: 0          // 电流 0.01A
        property int thrusterFb: 0       // 推进器反馈位
        property string lastCmdAck: ""   // 最近一条命令应答

        // ── 解析状态机 ──
        property var buf: []             // 字节缓冲
        property int stage: 0            // 0=找头1 1=找头2 2=收LEN 3=收BODY+CRC
        property int bodyNeed: 0         // LEN+CMD+PAYLOAD+CRC2 剩余字节数
        property var body: []

        function reset() {
            buf = []; stage = 0; bodyNeed = 0; body = []
        }

        // CRC16-Modbus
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

        function hexToBytes(hexText) {
            var out = []
            var parts = hexText.trim().split(/\s+/)
            for (var i = 0; i < parts.length; ++i) {
                if (parts[i].length < 2) continue
                var v = parseInt(parts[i], 16)
                if (!isNaN(v)) out.push(v)
            }
            return out
        }

        function u16le(b, off) { return b[off] | (b[off + 1] << 8) }
        function i16le(b, off) { var v = u16le(b, off); return v >= 0x8000 ? v - 0x10000 : v }

        // 按命令字解码 payload（0x01=状态帧 0x02=ACK 0x03=声纳原始帧）
        function decode(cmd, p) {
            if (cmd === 0x01 && p.length >= 14) {
                depth     = i16le(p, 0)
                heading   = u16le(p, 2)
                pitch     = i16le(p, 4)
                roll      = i16le(p, 6)
                temp      = i16le(p, 8)
                voltage   = u16le(p, 10)
                current   = u16le(p, 12)
            } else if (cmd === 0x02 && p.length >= 1) {
                lastCmdAck = "ACK 0x" + p[0].toString(16).toUpperCase()
                          + (p[0] === 1 ? " 成功" : " 失败")
            } else if (cmd === 0x03 && p.length >= 2) {
                // 声纳帧: BEAM_NUM(1) + RANGE_M(1) + 波束数据 → 直接喂给声纳
                var n = p[0]
                var beams = []
                for (var i = 0; i < n && 2 + i < p.length; ++i)
                    beams.push(p[2 + i] * 0.1)
                if (beams.length > 0) sonarPage.addWaterfallFrame(beams)
            }
        }

        // 单字节入状态机
        function feedByte(b) {
            buf.push(b)
            if (stage === 0) {
                if (b === 0xAA) stage = 1
                buf = [b]
            } else if (stage === 1) {
                if (b === 0x55) { stage = 2; buf = [0xAA, 0x55] }
                else stage = (b === 0xAA) ? 1 : 0
            } else if (stage === 2) {
                bodyNeed = b + 2          // LEN+CMD+PAYLOAD 之后还有 CRC 2字节
                body = [b]
                stage = 3
            } else {
                body.push(b)
                bodyNeed--
                if (bodyNeed === 0) {
                    // body = [LEN, CMD, payload..., crcL, crcH]
                    var len = body[0]
                    var cmd = body[1]
                    var payload = body.slice(2, 2 + len)
                    var crcRecv = body[2 + len] | (body[3 + len] << 8)
                    var frame = [0xAA, 0x55].concat(body.slice(0, 2 + len))
                    if (crc16(frame.slice(2)) === crcRecv) {
                        decode(cmd, payload)
                    } // CRC 错则静默丢帧
                    reset()
                }
            }
        }

        // 从 hex 文本喂入（串口回调入口）
        function feedHex(hexText) {
            var bytes = hexToBytes(hexText)
            for (var i = 0; i < bytes.length; ++i) feedByte(bytes[i])
        }
    }

    // ═══════ 网络 JSON 解析（兼容常见传感器推送格式） ═══════
    function handleNetJson(text) {
        var doc
        try { doc = JSON.parse(text) } catch (e) {
            logNet("JSON解析失败: " + text.substring(0, 80))
            return
        }
        var obj = (doc.type !== undefined && doc.data !== undefined) ? doc.data : doc

        if (obj.depth !== undefined)     proto.depth   = obj.depth
        if (obj.heading !== undefined)   proto.heading = obj.heading
        if (obj.pitch !== undefined)     proto.pitch   = obj.pitch
        if (obj.roll !== undefined)      proto.roll    = obj.roll
        if (obj.temp !== undefined)      proto.temp    = obj.temp
        if (obj.voltage !== undefined)   proto.voltage = Math.round(obj.voltage * 100)
        if (obj.current !== undefined)   proto.current = Math.round(obj.current * 100)

        // 声纳数据走 WebSocket 的场景
        if (obj.sonar !== undefined && obj.sonar.beams !== undefined) {
            sonarPage.addWaterfallFrame(obj.sonar.beams)
        }
        if (obj.type === "sonar" && obj.beams !== undefined) {
            sonarPage.addWaterfallFrame(obj.beams)
        }
        if (obj.status !== undefined) logNet("状态: " + obj.status)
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
        function onDataReceived(hexText) {
            rxHexText = hexText.trim() + "\n" + rxHexText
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
                streamPage.setDiscoveredIp(ip)
            }
        }
    }
}
