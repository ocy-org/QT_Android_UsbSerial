# 仿水下机器人安卓端上位机

基于 **Qt 6.8 / QML + C++** 的 Android 平台上位机，集成 USB 串口通信、网络数据链路、
声纳数据可视化与 RTSP/RTMP 流媒体预览，适配 ARM64 真机运行。

## 功能总览

| 菜单 | 功能 |
|------|------|
| 通信管理 | USB 串口扫描/收发、HEX 回显；WebSocket/MQTT 连接；UDP 心跳自动发现下位机并联动各页面 |
| 状态监测 | 深度/航向/俯仰/横滚/温度/电压/电流实时显示（串口二进制协议 + 网络 JSON 双数据源） |
| 声纳点云 | 声纳瀑布图 + 极坐标伪彩点云（GPU 渲染），支持硬件数据与内置自检模拟源 |
| 流媒体预览 | RTSP/RTMP 拉流播放、拍照；页面切换自动停止拉流 |

## 架构

```
QML(UI层)  Main.qml + CommPage/StatusPage/SonarPage/StreamPlayerView
    │  属性绑定 / 信号槽
C++(业务层) SerialManager   USB串口（JNI 桥接 Android UsbSerialHelper）
            NetworkManager  WebSocket/MQTT + UDP 心跳发现
            SonarLink       声纳服务器 TCP 客户端
            SelfTestSource  声纳自检数据源
            FFmpegDecoder   独立线程拉流/解码/录像/拍照
            PlayerController / VideoItem   QML 视频接口
            WaterfallItem / PointCloudItem Scene Graph 自定义渲染
```

## 关键技术

- **二进制协议解析**：AA 55 帧头 + LEN + CMD + CRC16-Modbus 流式状态机，抗粘包/断帧，CRC 校验失败静默丢弃并重新同步
- **UDP 心跳发现**：下位机每 2s 广播 `{"type":"sensor_server","ws_url":...}`，上位机 6s 超时判定离线；IP 变化才发信号（去抖），并自动联动通信页/声纳页/流媒体页
- **MQTT 条件编译**：`__has_include(<QtMqtt/QMqttClient>)` 探测，无 MQTT 库时功能自动降级为 WebSocket-only
- **FFmpeg 线程安全设计**（重点）：
  - `std::call_once` 保证 `avformat_network_init()` 进程级仅执行一次，线程退出**不调用** `avformat_network_deinit()`（避免全局状态竞争）
  - 注册 `AVIOInterruptCB`，`stop()` 置位后立即打断阻塞中的连接/读包，无需依赖超时等待
  - `std::mutex::try_lock` 防止两个解码线程并发运行；最新帧/录像路径由 `QMutex` 保护
- **声纳点云 GPU 渲染**：自定义 `QQuickItem::updatePaintNode`，`QSGGeometry::ColoredPoint2D` 顶点（波束方点 + 邻近波束深度连续时自动连接成弧带），jet 伪彩色带，UI 线程与渲染线程经 mutex 交换帧数据
- **录像**：packet 级 remux（不重编码），`av_rescale_q` 时间戳转换，MP4 封装

## 构建

```bash
# 环境：Qt 6.8+ / Android NDK (arm64-v8a) / CMake ≥ 3.16
# FFmpeg so 位于 3rdparty/ffmpeg/include 与 android/libs/<ABI>/
cmake -B build -DCMAKE_ANDROID_ARCH_ABI=arm64-v8a ...
cmake --build build
```

目录结构：

```
3rdparty/ffmpeg   FFmpeg 头文件
android/          Android 工程（JNI Helper、清单、gradle）
android/libs/     FFmpeg 预编译 so（按 ABI）
include/ lib/     QtMqtt 头文件与 so（可选）
qml/              子页面 QML
src/              全部 C++ 源码
Main.qml          主窗口与信号路由
```
安卓端上位机 (QtUsbSerial)
├── 通信管理 (CommPage)
│   ├── 串口：设备扫描 / 打开关闭 / 收发 / 原始HEX回显（JNI 桥接 Android UsbSerialHelper）
│   ├── 网络：WebSocket / MQTT(可选) 连接、手动输入地址
│   ├── UDP 心跳自动发现：自动填充下位机 IP（联动串口页/声纳页/流媒体页）
│   └── 运行日志 / 网络日志 / RX HEX 三窗口
├── 状态监测 (StatusPage)
│   └── 深度/航向/俯仰/横滚/温度/电压/电流（二进制协议或网络 JSON 双通道）
├── 声纳点云 (SonarPage)
│   ├── 瀑布图 (WaterfallItem)
│   ├── 极坐标伪彩点云 (PointCloudItem，GPU 渲染)
│   ├── 自检模拟源 (SelfTestSource / 内置模拟目标)
│   └── SonarLink：声纳服务器 TCP 连接（自动跟随发现的 IP）
└── 流媒体预览 (StreamPlayerView)
    ├── RTSP/RTMP 拉流播放（协议/IP/端口/路径可配）
    ├── 拍照
    └── 非激活页自动停流

## 数据链路

1. **遥测**：下位机 → 串口(HEX) → 协议状态机 → StatusPage；或 → WebSocket JSON → handleNetJson → StatusPage
2. **发现**：UDP 广播 → 解析 ws_url → IP 联动（串口页填地址 / 声纳 9001 重连 / 流媒体页填 IP）
3. **视频**：FFmpeg 子线程 RTSP/RTMP → 解码 → RGBA → `frameReady` → VideoItem（33ms 节流）
4. **声纳**：串口 0x03 帧 / WebSocket JSON / 自检源 → `addWaterfallFrame` → 渲染线程构顶点 → GPU
