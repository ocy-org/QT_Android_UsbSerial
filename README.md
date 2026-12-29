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

### 功能图
<img width="1080" height="2280" alt="8a17caa286ce2a06f269cd29904a1b46" src="https://github.com/user-attachments/assets/0eb8baf7-6c69-461c-8af4-bb95b2d76467" />
<img width="1080" height="2280" alt="0cb7954c2524b7cd0c74d686efcece9d" src="https://github.com/user-attachments/assets/e3285d2f-44ed-4440-ac5a-16b59f01e387" />
<img width="1080" height="2280" alt="7d4ee490b73f0eeda6eddef2e0651a6b" src="https://github.com/user-attachments/assets/becf32a4-407d-4f1a-a963-d27f5e963108" />
<img width="1080" height="2280" alt="55d597f8e8e9b6fc92ea3b9bf96ee18c" src="https://github.com/user-attachments/assets/7ff50c60-71b1-449a-ae98-c9aaa9152e81" />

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
<img width="750" height="435" alt="image" src="https://github.com/user-attachments/assets/808ee701-2e17-4c58-8ac1-ebad48fcc6b4" />

## 关键技术

- **USB转串口开发**：Android 的 USB Host（OTG）串口访问由系统 UsbManager + UsbDeviceConnection 提供，这套 API 只有 Java/Kotlin 能调，usb-serial-for-android集成了这些特性，Qt + Android可以通过JNI调用usb-serial-for-android实现USB转串口功能开发(不需要root权限)。
- 注意：Qt 的 QSerialPort 在 Android 上对 USB 转串口（CH340/CP210x/FT232 等）基本不可用，它只认 /dev/ttyS* 这类系统串口，/dev/ttyS*这类文件必须是root权限才能访问。
- **二进制协议解析**：AA 55 帧头 + LEN + CMD + CRC16-Modbus 流式状态机，抗粘包/断帧，CRC 校验失败静默丢弃并重新同步
- **UDP 心跳发现**：Websocket/MQTT/RTSP/RTMP等服务的服务端每 2s 广播 `{"type":"sensor_server","ws_url":...}`，上位机 6s 超时判定离线；IP 变化才发信号（去抖），并自动联动通信页/声纳页/流媒体页
- **MQTT 条件编译**：`__has_include(<QtMqtt/QMqttClient>)` 探测，无 MQTT 库时功能自动降级为 WebSocket-only
- **FFmpeg 线程安全设计**（重点）：
  - `std::call_once` 保证 `avformat_network_init()` 进程级仅执行一次，线程退出**不调用** `avformat_network_deinit()`（避免全局状态竞争）
  - 注册 `AVIOInterruptCB`，`stop()` 置位后立即打断阻塞中的连接/读包，无需依赖超时等待
  - `std::mutex::try_lock` 防止两个解码线程并发运行；最新帧/录像路径由 `QMutex` 保护
- **声纳点云 GPU 渲染**：自定义 `QQuickItem::updatePaintNode`，`QSGGeometry::ColoredPoint2D` 顶点（波束方点 + 邻近波束深度连续时自动连接成弧带），jet 伪彩色带，UI 线程与渲染线程经 mutex 交换帧数据
- **录像**：packet 级 remux（不重编码），`av_rescale_q` 时间戳转换，MP4 封装

## 构建

### android SDK 编译FFmpeg
以下是编译脚本build_ffmpeg_arm64.sh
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

### android SDK 编译Qtmqtt
请查阅我的博文：【QT android】mqtt编译及应用以及websocket应用
https://blog.csdn.net/liangyuna8787/article/details/172834225?spm=1001.2014.3001.5502

## 数据链路

1. **遥测**：下位机 → 串口(HEX) → 协议状态机 → StatusPage；或 → WebSocket JSON → handleNetJson → StatusPage
2. **发现**：UDP 广播 → 解析 ws_url → IP 联动（串口页填地址 / 声纳 9001 重连 / 流媒体页填 IP）
3. **视频**：FFmpeg 子线程 RTSP/RTMP → 解码 → RGBA → `frameReady` → VideoItem（33ms 节流）
4. **声纳**：串口 0x03 帧 / WebSocket JSON / 自检源 → `addWaterfallFrame` → 渲染线程构顶点 → GPU

# 功能效果图
## 通信管理
### 串口通信
OTG+2个USB转串口设备（CH340/CP210x/FT232等）<br>
<img width="1536" height="864" alt="image" src="https://github.com/user-attachments/assets/7bd1ac60-2d12-4c7f-8ade-be1eb3577568" />
打开串口弹出授权窗口<br>
<img width="1080" height="2280" alt="268f8aca297ba4945f31a373208499c5" src="https://github.com/user-attachments/assets/2e089962-8072-42b5-bb97-4071aa7c5167" />
PC端的串口调试工具<br>
<img width="494" height="453" alt="069baa4e-7801-4220-8dd8-7b9416761296" src="https://github.com/user-attachments/assets/dcfba7f0-3423-4a1f-a5c1-b4766deca36d" />
PC端发送串口数据，android端接收到串口数据，并显示到可视化中
<img width="1080" height="2280" alt="0cb7954c2524b7cd0c74d686efcece9d" src="https://github.com/user-attachments/assets/fb679c87-6d08-471c-b74b-f2c70f1b4dca" />


