# 仿水下机器人Android上位机

基于 **Qt 6 / QML + Android NDK（FFmpeg）** 的水下机器人地面站应用，实现 USB 串口二进制工控协议通信、WebSocket/MQTT 网络遥测、UDP 心跳自动发现下位机、二进制帧 CRC16 解析状态机、声纳瀑布图/极坐标点云 GPU 渲染，以及 RTSP/RTMP 流媒体播放（含拍照/录像）。

## 功能图
<img width="1080" height="2280" alt="8a17caa286ce2a06f269cd29904a1b46" src="https://github.com/user-attachments/assets/0eb8baf7-6c69-461c-8af4-bb95b2d76467" />
<img width="1080" height="2280" alt="0cb7954c2524b7cd0c74d686efcece9d" src="https://github.com/user-attachments/assets/e3285d2f-44ed-4440-ac5a-16b59f01e387" />
<img width="1080" height="2280" alt="7d4ee490b73f0eeda6eddef2e0651a6b" src="https://github.com/user-attachments/assets/becf32a4-407d-4f1a-a963-d27f5e963108" />
<img width="1080" height="2280" alt="55d597f8e8e9b6fc92ea3b9bf96ee18c" src="https://github.com/user-attachments/assets/7ff50c60-71b1-449a-ae98-c9aaa9152e81" />

## 目录

- [功能总览](#功能总览)
- [技术架构](#技术架构)
- [核心设计亮点](#核心设计亮点)
- [文件清单](#文件清单)
- [数据流](#数据流)
- [线程模型](#线程模型)
- [协议说明](#协议说明)
- [已知设计约束与坑](#已知设计约束与坑)
- [构建与部署](#构建与部署)
- [验证清单](#验证清单)

## 功能总览

| 功能 | 说明 |
|---|---|
| 🔌 串口通信 | USB 串口收发（Android UsbSerialHelper JNI 桥），收发十六进制回显 |
| 📡 网络遥测 | WebSocket / MQTT 双后端，解析中文键名 JSON 传感器帧（深度/温度/姿态/电压/漏水…） |
| 💓 心跳发现 | UDP 45454 广播监听：自动发现服务端 ws_url，6 秒超时判定离线（容忍丢 3 包） |
| 🎛 状态监测 | 深度(cm)、艏向/俯仰/横滚(0.1°)、温度、电压电流、漏水告警实时显示 |
| 🌊 声纳显示 | 瀑布图（WaterfallItem）+ 极坐标点云（GPU QSGGeometry 渲染、jet 伪彩色、波束连接带） |
| 🎬 流媒体 | FFmpeg拉流播放RTSP/RTMP，33ms 节流出帧；拍照(JPEG 92)、packet 级录像(mp4) |
| 🧪 自测源 | 内置 SelfTestSource 模拟声纳帧，无硬件可全链路自测 |
| 📋 日志 | 运行日志/网络日志/串口十六进制回显三路独立显示，错误横幅顶部告警 |

## 技术架构

    ┌─ Main.qml ──────────── 主窗体：TabBar 四页签 + 协议解析状态机(JSON 嵌在 QML)
    │     ├─ CommPage        通信管理（串口/网络配置、日志回显）
    │     ├─ StatusPage      状态监测（绑定 proto 状态属性）
    │     ├─ SonarPage       声纳点云/瀑布图
    │     └─ StreamPlayerView 流媒体预览（active 控制懒加载）
    ├─ SerialManager        串口后端（dataReceived(hex) → proto.feedHex）
    ├─ NetworkManager       WebSocket/MQTT 连接 + UDP 心跳发现 + 超时判定
    ├─ SonarLink            声纳数据链路
    ├─ SelfTestSource       自测帧源（10Hz 模拟波束）
    ├─ WaterfallItem        声纳瀑布图（QQuickItem 渲染）
    ├─ PointCloudItem       极坐标点云（QSGGeometry GPU 渲染）
    ├─ PlayerController     流媒体控制门面（URL→解码、拍照/录像、媒体目录）
    └─ FFmpegDecoder        FFmpeg 解码线程（rtsp/rtmp、AVIO 中断回调、录像复用）

## 核心设计亮点

### 1. 纯 QML 二进制协议状态机
协议解析直接嵌入 Main.qml（QtObject `proto`）：
- 字节流状态机：找 A5 → 找 5A → 收 LEN → 收 BODY(+2B CRC)，`body.length >= bodyLen+3` 即封帧；
- CRC16-Modbus（0xA001 多项式）校验，**三种 CRC 覆盖范围自动试探**（CMD+PAYLOAD / LEN+CMD+PAYLOAD / PAYLOAD），兼容上位机固件版本差异；
- 失败帧打日志（recv/cmd 十六进制），成功帧解出 17 字节遥测（0x01/0x02）与声纳波束帧（0x03 → 瀑布图）。

### 2. 双通道数据融合
同一组状态属性 `proto.*` 可由两种数据源写入：
- 串口二进制帧（feedHex → feedByte → decode）；
- 网络 JSON 帧（WebSocket/MQTT → handleNetJson，中文键名"深度/温度/横滚…"，单位自动换算 ×100/×10）。
任一通道到达均刷新 UI，goodFrames 计数统一统计。

### 3. UDP 心跳自动发现（零配置联网）
- 服务端每 2 秒广播 `{"type":"sensor_server","ws_url":...}`；
- App 绑定 45454（ShareAddress | ReuseAddressHint），发现即同步 CommPage 地址栏（**幂等**：已在地址栏则不重复操作，另有 1s Timer 兜底）；
- 心跳判定：每 1s 检查，距上次广播 >6s 判离线；setServerOnline 内部去抖，状态不变不发信号。

### 4. FFmpeg 流媒体：可中断、可录像、可拍照
- **AVIO interrupt_callback**：stop() 置 m_running=false 立即打断阻塞中的连接/读包，worker 线程 wait(6000) 必退出；
- **重入保护**：std::mutex try_to_lock，保证同一时刻只有一个 run()；
- **录像**：packet 级 copy 直写 MP4（不解码），pts/dts 按 time_base 重缩放（AV_ROUND_NEAR_INF），codecpar 原样复制；
- **拍照**：从最新帧缓存（m_lastFrame，m_ctlMtx 保护）取图存 JPEG 质量 92；
- 出帧节流 33ms（≈30fps），QImage copy() 脱离解码缓冲后跨线程投递；
- avformat_network_init 用 std::call_once 只做一次，**绝不 deinit**（全局状态不能随线程退出拆）。

### 5. GPU 声纳点云渲染（PointCloudItem）
- QSGGeometry ColoredPoint2D 布局（x,y float + rgba ubyte）+ QSGVertexColorMaterial，**逐字节匹配内置属性，零驱动兼容问题**；
- 顶点预算：每波束 1 方点(6 顶点) + 相邻波束连接带(12 顶点)，深度差 <6m 才补连接带（避免横跨空洞），虚线弧 → 连续弧带；
- jet 伪彩色按距离衰减；点径随面板宽度自适应（≈波束角间隔 60%）；
- 数据入口互斥保护 m_pending + m_hasNew，addPolarFrame 必调 update() 触发渲染线程；
- 自测模式（10Hz 模拟：海底弧线 95m + 两个游动目标 40m/60m + 随机噪声）优先于真实数据，不混画。

### 6. USB转串口开发
- Qt 的 QSerialPort 在 Android 上对 USB 转串口（CH340/CP210x/FT232 等）基本不可用，它只认 /dev/ttyS* 这类系统串口，/dev/ttyS*这类文件必须是root权限才能访问。<br>
- Android 的 USB Host（OTG）串口访问由系统 UsbManager + UsbDeviceConnection 提供，这套 API 只有 Java/Kotlin 能调，usb-serial-for-android集成了这些特性，Qt + Android可以通过JNI调用usb-serial-for-android实现USB转串口功能开发(不需要root权限)。<br>

## 文件清单

    ├── main.cpp                 入口：类型注册、JNI 调 UsbSerialHelper.init、QML 诊断日志
    ├── Main.qml                 主窗体 + 协议状态机 + 网络 JSON 解析 + 信号路由
    ├── qml/
    │   ├── CommPage.qml         通信管理页（串口/网络配置、地址同步、日志）
    │   ├── StatusPage.qml       状态监测页
    │   ├── SonarPage.qml        声纳页（瀑布图 + 点云）
    │   └── StreamPlayerView.qml 流媒体预览页
    ├── src/
    │   ├── serialmanager.h/.cpp USB 串口后端（hex 收发）
    │   ├── networkmanager.h/.cpp WS/MQTT 连接 + UDP 心跳发现/超时
    │   ├── sonarlink.h/.cpp     声纳数据链路
    │   ├── selftestsource.h/.cpp 自测帧源（10Hz）
    │   ├── waterfallitem.h/.cpp 声纳瀑布图渲染
    │   ├── pointclouditem.h/.cpp GPU 极坐标点云
    │   ├── ffmpegdecoder.h/.cpp FFmpeg 解码线程（播放/录像/拍照）
    │   ├── playercontroller.h/.cpp 流媒体控制门面 + 媒体目录
    │   └── videoitem.h/.cpp     QML 视频显示项
    ├── android/                 Android 打包源（UsbSerialHelper JNI、so 库）
    ├── lib/libQt6Mqtt_arm64-v8a.so  预编译 MQTT 库（Android 附加库）
    └── 3rdparty/ffmpeg/include  FFmpeg 头文件（so 按 ABI 链接）

## 数据流

### 遥测链路

    下位机 ─串口─▶ SerialManager ─hex─▶ proto.feedHex ─▶ 状态机解帧 ─▶ proto.* ─▶ StatusPage
         └─广播(UDP 45454)─▶ NetworkManager ─发现 ws_url─▶ CommPage 自动填地址
              └─WebSocket/MQTT─▶ handleNetJson ─▶ proto.*（同一状态源）

### 声纳链路

    0x03 波束帧 ─▶ proto.decode ─▶ sonarPage.addWaterfallFrame
    SonarLink / SelfTestSource ─▶ SonarPage ─▶ WaterfallItem / PointCloudItem(GPU)

### 流媒体链路

    StreamPlayerView ─▶ PlayerController.playStream(url)
         └─▶ FFmpegDecoder.run(工作线程) ─▶ frameReady(QImage) ─▶ VideoItem 显示
              ├─ capturePhoto ─▶ m_lastFrame ─▶ JPEG(92)
              └─ startRecord  ─▶ packet copy ─▶ mp4（time_base 重缩放）

## 线程模型

| 线程 | 职责 | 退出保障 |
|---|---|---|
| GUI（Qt 主线程） | QML、串口/网络回调、协议解析、proto.* 写入 | — |
| FFmpeg 解码线程 | avformat 读流 → avcodec 解码 → sws RGBA → frameReady | interrupt_callback 立即打断；stop wait(6s)；m_runMtx 防重入 |
| 点云模拟定时器 | 10Hz 生成模拟帧（GUI 线程 QTimer） | testing 标志 + timer.stop |
| 渲染线程 | updatePaintNode 消费 m_pending | QMutex 保护 m_pending/m_hasNew |

## 协议说明

### 串口二进制帧（帧头 A5 5A）

    A5 5A | LEN(1B) | CMD(1B) | PAYLOAD(LEN-1 B) | CRC16(2B LE)

- CRC16-Modbus：初值 0xFFFF，多项式 0xA001，覆盖范围自动试探三种；
- CMD 0x01/0x02（≥17B）：深度(i16 cm)、温度(i16 0.1℃)、横滚/俯仰(i16 0.1°)、
  电流(i16 0.01A)、电压(u16 0.01V)、漏水(u8)、艏向(u16 0.1°)、声呐距离(u16 cm)；
- CMD 0x03：波束数 N(1B) + N×0.1m 距离 → 瀑布图帧。

### 网络 JSON 帧

    { "type": "sensor_server" }                 // UDP 心跳（被过滤，只用于发现）
    { "payload": { "sensors": {...} } } 或直接 sensors 键名：
      "深度"(m→cm×100) "温度"(→0.1℃) "横滚"/"俯仰"(→0.1°) "电压"(→0.01V)
      "漏水"(bool) "艏向"（兼容键"罗盘"）"声呐距离"(m)

### UDP 广播（端口 45454）

    {"type":"sensor_server","ws_url":"ws://<ip>:<port>"}   // 每 2s 一次，6s 超时判离线

## 已知设计约束与坑

1. **网络模块只 init 不 deinit**：avformat_network_init 用 call_once；线程退出时绝不能 deinit 全局状态。
2. **open 失败时 fmt 归属不确定**：avformat_open_input 失败后 fmt 可能已释放也可能没有，须统一判空再 free。
3. **MQTT 库条件编译**：`__has_include(<QtMqtt/QMqttClient>)` 探测；Android 侧靠预编译 so + QT_ANDROID_EXTRA_LIBS 注入，桌面无库时 MQTT 后端自动消失，仅剩 WebSocket。
4. **PointCloudItem 三大件缺一不可**：`ItemHasContents` 标志（否则 updatePaintNode 永不调用）、材质（否则永不渲染）、addPolarFrame 里的 update()（否则渲染线程不跑）。
5. **onDiscoveredUrlChanged 必须有人消费**：否则 applyDiscoveredIp 永远不会被调用，IP 停留在默认值——已修复并加 1s Timer 兜底（幂等，地址已在栏则无操作）。
6. **帧率节流**：解码帧按 33ms 节流 emit，防止高帧率源刷爆 GUI 事件循环；拍照取的是节流后的最新帧。
7. **录像 time_base 重缩放**：输入流 inTb → 输出流 time_base，pts/dts/duration 三项都要缩放，pos 置 -1。

## 构建与部署

依赖：

    Qt 6.8+（Android arm64-v8a kit）
    组件：Quick / WebSockets / Network / Widgets
    FFmpeg（android/libs/<ABI>/ 下 libavformat/avcodec/avutil/swscale/swresample.so）
    可选：libQt6Mqtt_arm64-v8a.so（lib/ 目录）

构建：

    # Qt Creator 选择 Android kit 直接构建；或命令行：
    cmake -B build -DCMAKE_PREFIX_PATH=<Qt/6.8/android_arm64_v8a> \
          -DANDROID_ABI=arm64-v8a -DCMAKE_TOOLCHAIN_FILE=<NDK>/build/cmake/android.toolchain.cmake
    cmake --build build

android SDK 编译FFmpeg：
```
#!/bin/bash
set -e

FFMPEG_VER=6.1.1
NDK=${ANDROID_NDK_ROOT:-$HOME/Android/Sdk/ndk/27.2.12479018}
API=24
ARCH=aarch64

ls $NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/ | grep aarch64

TOOLCHAIN=$NDK/toolchains/llvm/prebuilt/linux-x86_64

wget -c https://ffmpeg.org/releases/ffmpeg-$FFMPEG_VER.tar.xz
rm -rf ffmpeg-$FFMPEG_VER
tar xf ffmpeg-$FFMPEG_VER.tar.xz
cd ffmpeg-$FFMPEG_VER

export PKG_CONFIG_PATH=""
export CC=$TOOLCHAIN/bin/aarch64-linux-android$API-clang
export CXX=$TOOLCHAIN/bin/aarch64-linux-android$API-clang++
export SYSROOT=$TOOLCHAIN/sysroot

./configure \
  --prefix=$(pwd)/out/arm64-v8a \
  --target-os=android \
  --arch=$ARCH \
  --cpu=armv8-a \
  --enable-cross-compile \
  --sysroot=$SYSROOT \
  --cc=$CC \
  --cxx=$CXX \
  --enable-shared --disable-static \
  --disable-programs --disable-doc --disable-debug \
  --disable-everything \
  --enable-network \
  --enable-protocol=tcp,udp,rtp,rtsp,http,https \
  --enable-demuxer=rtsp,h264,hevc,mpegts,flv,mov \
  --enable-decoder=h264,hevc,aac \
  --enable-parser=h264,hevc,aac \
  --enable-swscale \
  --enable-small

make -j$(nproc)
make install STRIP=$TOOLCHAIN/bin/llvm-strip

echo "=========================================="
echo "编译完成！"
mkdir -p ffmpeg_install/include
cp -r ./ffmpeg-6.1.1/out/arm64-v8a/include/* ffmpeg_install/include/
mkdir -p ffmpeg_install/android/libs/arm64-v8a
cp ./ffmpeg-6.1.1/out/arm64-v8a/lib/*.so ffmpeg_install/android/libs/arm64-v8a/
echo "=========================================="
echo "头文件及so库目录：ffmpeg_install"
```
android SDK 编译Qtmqtt:
```
请查阅我的博文：【QT android】mqtt编译及应用以及websocket应用
https://blog.csdn.net/liangyuna8787/article/details/172834225?spm=1001.2014.3001.5502
```
运行前准备：

    下位机（用PC机模拟）与安卓端在同一局域网；下位机开启 UDP 45454 广播 + WebSocket 服务；
    或在通信管理页手动输入 ws://<ip>:<port> / MQTT 地址。

## 验证清单

| # | 验证项 | 预期 |
|---|---|---|
| 1 | 启动 App | 状态"监听UDP心跳中(45454)"，Main.qml 加载成功日志 |
| 2 | 下位机开机广播 | 状态"发现服务器心跳"，地址栏自动填入 IP，"下位机在线" |
| 3 | 下位机关机 6s | "下位机离线（心跳超时）"横幅告警 |
| 4 | 串口插入 | "串口已打开"，十六进制回显出现 A5 5A 帧流 |
| 5 | 二进制遥测帧 | StatusPage 深度/温度/姿态/电压实时刷新，goodFrames 增长 |
| 6 | 篡改 CRC 字节 | badFrames 增长，日志"CRC校验失败 recv=0x.. cmd=0x.." |
| 7 | WebSocket 连接 | "WebSocket已连接"，JSON 遥测帧刷新状态页 |
| 8 | 声纳 0x03 帧 | 瀑布图滚动出新帧 |
| 9 | 点云自测 | 出现海底弧线+两个游动目标+噪声点，关闭自测清屏 |
| 10 | 流媒体播放 | rtsp://… 播放成功，状态"播放中 WxH" |
| 11 | 拍照 | photo_YYYYMMDD_HHmmss.jpg 落盘，photoSaved 信号 |
| 12 | 录像/停止 | 录像中提示路径，停止后 mp4 完整可播 |
| 13 | 关流服务器后停止 | ≤6s 内线程退出，状态"已停止"，无卡死 |

---

# 与被项目相关的应用工具
### 串口设备
OTG+2个USB转串口设备（CH340/CP210x/FT232等）<br>
<img width="1536" height="864" alt="image" src="https://github.com/user-attachments/assets/7bd1ac60-2d12-4c7f-8ade-be1eb3577568" />
PC端的串口调试工具<br>
<img width="494" height="453" alt="069baa4e-7801-4220-8dd8-7b9416761296" src="https://github.com/user-attachments/assets/dcfba7f0-3423-4a1f-a5c1-b4766deca36d" />

### Websocket服务端
<img width="866" height="929" alt="image" src="https://github.com/user-attachments/assets/6b65df8c-f0cc-4503-831b-c026fd1e24cf" />

### MQTT服务器和客户端
见https://github.com/ocy-org/IoT-Comm

### RTSP/RTMP流媒体服务器和推流端
见https://github.com/ocy-org/FFmpeg-rtsprtmp

*QtUsbSerial v0.1 · Qt6 / QML · Android NDK · FFmpeg · WebSocket / MQTT / USB Serial*
