import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PlayerController 1.0

// 流媒体预览页（RTSP/RTMP 播放 + 拍照），由 Main.qml 的 TabBar 切换
Item {
    id: streamView

    PlayerController {
        id: player
        onStatusChanged: (status) => streamView.statusText = status
        onPhotoSaved: (path) => toast.show("照片已保存: " + path)
    }

    property int protoMode: 0              // 0=RTSP 1=RTMP
    property string statusText: "待机"
    property bool active: false            // 由 Main.qml 绑定：非激活页自动停止拉流

    onActiveChanged: {
        if (!active) {
            player.stopStream()
            statusText = "待机"
        }
    }

    // 拼接播放地址：协议://IP:端口+路径
    function buildUrl() {
        var proto = protoMode === 0 ? "rtsp" : "rtmp"
        var ip   = ipInput.text.trim()
        var port = portInput.text.trim()
        var path = pathInput.text.trim()
        if (ip === "") return ""
        if (path !== "" && !path.startsWith("/")) path = "/" + path
        return proto + "://" + ip + ":" + port + path
    }

    // ★ 网络发现到服务器后自动填入 IP（不覆盖用户手动输入的自定义值）
    function setDiscoveredIp(ip) {
        if (ipInput.text === "" || ipInput.text === "192.168.10.51")
            ipInput.text = ip
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        // ═══════ 连接参数（白底卡片） ═══════
        Rectangle {
            Layout.fillWidth: true
            Layout.margins: 8
            Layout.topMargin: 8
            color: "#ffffff"
            radius: 8
            border.color: "#e0e0e0"
            implicitHeight: paramCol.implicitHeight + 20

            ColumnLayout {
                id: paramCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                // ── 行1：协议(半行) + 服务器IP ──
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Label { text: "协议"; font.pixelSize: 14; font.bold: true; color: "#333333"
                            Layout.alignment: Qt.AlignVCenter }
                    ComboBox {
                        id: protoBox
                        Layout.preferredWidth: 110
                        model: ["RTSP", "RTMP"]
                        font.pixelSize: 14
                        onCurrentIndexChanged: {
                            streamView.protoMode = currentIndex
                            // 切协议时端口跟随默认值（用户改过则不动）
                            if (currentIndex === 0 && portInput.text === "1935")
                                portInput.text = "8554"
                            else if (currentIndex === 1 && portInput.text === "8554")
                                portInput.text = "1935"
                        }
                    }

                    Label { text: "服务器 IP"; font.pixelSize: 14; font.bold: true; color: "#333333"
                            Layout.alignment: Qt.AlignVCenter }
                    TextField {
                        id: ipInput
                        Layout.fillWidth: true
                        text: "192.168.10.51"
                        font.pixelSize: 14
                        color: "#222222"
                        placeholderText: "流服务器 IP 地址"
                        background: Rectangle {
                            color: "#fafafa"
                            border.color: ipInput.activeFocus ? "#1976d2" : "#cccccc"
                            border.width: ipInput.activeFocus ? 2 : 1
                            radius: 6
                        }
                    }
                }

                // ── 行2：端口 + 路径 ──
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Label { text: "端口"; font.pixelSize: 14; font.bold: true; color: "#333333"
                            Layout.alignment: Qt.AlignVCenter }
                    TextField {
                        id: portInput
                        Layout.preferredWidth: 110
                        text: "8554"
                        font.pixelSize: 14
                        color: "#222222"
                        background: Rectangle {
                            color: "#fafafa"
                            border.color: portInput.activeFocus ? "#1976d2" : "#cccccc"
                            border.width: portInput.activeFocus ? 2 : 1
                            radius: 6
                        }
                    }

                    Label { text: "路径"; font.pixelSize: 14; font.bold: true; color: "#333333"
                            Layout.alignment: Qt.AlignVCenter }
                    TextField {
                        id: pathInput
                        Layout.fillWidth: true
                        text: "/live"
                        font.pixelSize: 14
                        color: "#222222"
                        placeholderText: "/live 或 /stream"
                        background: Rectangle {
                            color: "#fafafa"
                            border.color: pathInput.activeFocus ? "#1976d2" : "#cccccc"
                            border.width: pathInput.activeFocus ? 2 : 1
                            radius: 6
                        }
                    }
                }

                // ── 行3：播放 / 停止 / 拍照 ──
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Button {
                        text: "播放"; font.pixelSize: 14
                        onClicked: {
                            var u = streamView.buildUrl()
                            if (u === "") { toast.show("请先填写服务器 IP"); return }
                            player.playStream(u)
                        }
                    }
                    Button { text: "停止"; font.pixelSize: 14; onClicked: player.stopStream() }
                    Button {
                        text: "拍照"; font.pixelSize: 14
                        onClicked: if (!player.capturePhoto())
                                       toast.show("拍照失败：尚未收到视频帧")
                    }

                    Label {
                        Layout.fillWidth: true
                        text: streamView.statusText
                        color: "#999999"; font.pixelSize: 12
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignRight
                    }
                }
            }
        }

        // ═══════ 视频窗口（占满剩余空间，比例跟随推流端实际帧） ═══════
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 8
            Layout.topMargin: 0
            color: "#000000"
            radius: 8
            clip: true

            VideoItem {
                id: video
                anchors.centerIn: parent
                property real fw: player.currentFrame.width
                property real fh: player.currentFrame.height
                // 推流端是什么分辨率就按什么比例显示，不写死
                property real ratio: (fw > 0 && fh > 0) ? fw / fh : 4.0 / 3.0
                width: fw > 0 ? Math.min(parent.width, parent.height * ratio)
                              : parent.width
                height: fw > 0 ? width / ratio : parent.height
                frame: player.currentFrame
            }

            Label {
                anchors.centerIn: parent
                text: "等待视频流…"
                color: "#888888"; font.pixelSize: 16
                visible: player.currentFrame.width === 0
            }
        }
    }

    // 轻提示气泡
    Rectangle {
        id: toast
        function show(msg) { toastText.text = msg; toastAnim.restart() }
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom; anchors.bottomMargin: 40
        color: "#323232"; opacity: 0; radius: 6
        width: toastText.implicitWidth + 24; height: toastText.implicitHeight + 14
        z: 10
        Label { id: toastText; anchors.centerIn: parent; color: "white"; font.pixelSize: 13 }
        SequentialAnimation {
            id: toastAnim
            NumberAnimation { target: toast; property: "opacity"; to: 0.95; duration: 150 }
            PauseAnimation { duration: 2000 }
            NumberAnimation { target: toast; property: "opacity"; to: 0; duration: 300 }
        }
    }
}
