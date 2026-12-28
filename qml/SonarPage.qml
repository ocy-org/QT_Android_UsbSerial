import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    property var selfTest
    property var sonarLink
    property var serverIpFn

    function addWaterfallFrame(column) {
        if (page.selfTest.running)
            waterfall.addFrame(column)
    }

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

    Column {
        anchors.fill: parent
        spacing: 4

        // ── 上半：瀑布图 ──
        Item {
            width: parent.width
            height: (parent.height - 4) / 2
            WaterfallItem {
                id: waterfall
                anchors.fill: parent
                anchors.margins: 4
            }
            Rectangle {
                anchors.fill: parent
                color: "#000000"
                visible: !waterfall.hasData
                Text {
                    anchors.centerIn: parent
                    horizontalAlignment: Text.AlignHCenter
                    text: page.selfTest.running ? "自测运行中…"
                        : page.sonarLink.online ? "已连接，等待声纳数据…"
                        : page.serverIpFn() !== "" ? "发现服务端，连接中…"
                        : "等待UDP心跳发现服务端…"
                    color: "#888888"
                    font.pixelSize: 14
                }
            }
            ThemedButton {
                z: 2
                text: page.selfTest.running ? "停止自测" : "自测"
                anchors.top: parent.top; anchors.left: parent.left
                anchors.margins: 6
                onClicked: page.selfTest.running ? page.selfTest.stop() : page.selfTest.start()
            }
            ThemedButton {
                z: 2
                visible: false
                text: "清屏"
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.topMargin: 40
                anchors.margins: 6
                onClicked: {
                    page.selfTest.stop()
                    waterfall.clear()
                    pointCloud.clear()
                }
            }
        }

        // ── 下半：声纳点云（GPU 渲染）──
        Rectangle {
            width: parent.width
            height: (parent.height - 4) / 2
            color: "#0a1520"
            radius: 3
            border.color: "#e0e0e0"

            PointCloudItem {
                id: pointCloud
                anchors.fill: parent
                anchors.margins: 8
                maxRange: 100
                fanDeg: 120

                Connections {
                    target: page.sonarLink
                    function onFrameReceived(frameNo, beams, points) {
                        if (!page.selfTest.running)
                            waterfall.addFrame(beams)
                        if (!pointCloud.testing)
                            pointCloud.addPolarFrame(beams)
                    }
                }
                onFrameRendered: (n) => cloudInfo.text = "点数:" + n
            }

            Label {
                x: 8; y: 4
                color: "#66aacc"; font.pixelSize: 10
                text: "前视声纳 ±60° / 量程 100m"
            }
            Label {
                id: cloudInfo
                x: 8; y: parent.height - 20
                color: "#66aacc"; font.pixelSize: 10
                text: "点数:0"
            }
            Repeater {
                model: [25, 50, 75, 100]
                Rectangle {
                    x: pointCloud.width / 2 - width / 2
                    y: pointCloud.height - 8 - (pointCloud.height - 32) * modelData / 100
                    width: 2 * (pointCloud.height - 32) * modelData / 100
                    height: width
                    radius: width / 2
                    color: "transparent"
                    border.color: "#1e3a50"
                    border.width: 1
                }
            }
            ThemedButton {
                text: pointCloud.testing ? "自测 停止" : "自测"
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 6
                onClicked: pointCloud.testing ? pointCloud.stopSelfTest()
                                              : pointCloud.startSelfTest()
                background: Rectangle {
                    radius: 3
                    color: pointCloud.testing ? "#b71c1c" : "#37474f"
                }
            }
            Label {
                visible: !pointCloud.testing && cloudInfo.text === "点数:0"
                anchors.centerIn: parent
                color: "#888888"
                font.pixelSize: 13
                text: page.sonarLink.online ? "已连接，等待声纳数据…"
                    : page.serverIpFn() !== "" ? "发现服务端，连接中…"
                    : "等待UDP心跳发现服务端…（或点右上角【自测】）"
            }
        }
    }
}
