下面是一套适合 **Qt 6.8 + QML + FFmpeg 简单音视频播放器** 的软件架构与文件组织结构。当前项目还很轻量，建议先采用“清晰分层、不过度工程化”的结构，后续功能扩大时也容易演进。

**整体架构**

```text
QML UI 层
  |
  v
ViewModel / Controller 层
  |
  v
Player Core 播放核心层
  |
  v
FFmpeg 解封装 / 解码 / 同步 / 渲染 / 音频输出
```

推荐分为 5 层：

1. **UI 层**
   QML 页面、控件、样式、播放控制界面。

2. **应用控制层**
   C++ 暴露给 QML 的 `PlayerController` / `PlaylistModel`，负责连接 UI 与播放器核心。

3. **播放核心层**
   管理播放状态、线程、打开媒体、暂停、 seek、音量、倍速等。

4. **媒体处理层**
   使用 FFmpeg 进行解封装、音视频解码、时间戳同步。

5. **平台适配层**
   音频输出、视频帧渲染、日志、配置、工具类等。

---

**推荐目录结构**

```text
QSimplePlayer/
├── CMakeLists.txt
├── README.md
├── main.cpp
│
├── app/
│   ├── AppContext.h
│   ├── AppContext.cpp
│   ├── AppConfig.h
│   └── AppConfig.cpp
│
├── src/
│   ├── player/
│   │   ├── PlayerController.h
│   │   ├── PlayerController.cpp
│   │   ├── PlayerState.h
│   │   ├── PlayerCore.h
│   │   └── PlayerCore.cpp
│   │
│   ├── media/
│   │   ├── MediaSource.h
│   │   ├── MediaSource.cpp
│   │   ├── MediaInfo.h
│   │   ├── PacketQueue.h
│   │   ├── PacketQueue.cpp
│   │   ├── FrameQueue.h
│   │   └── FrameQueue.cpp
│   │
│   ├── ffmpeg/
│   │   ├── FFmpegContext.h
│   │   ├── FFmpegContext.cpp
│   │   ├── Demuxer.h
│   │   ├── Demuxer.cpp
│   │   ├── AudioDecoder.h
│   │   ├── AudioDecoder.cpp
│   │   ├── VideoDecoder.h
│   │   └── VideoDecoder.cpp
│   │
│   ├── audio/
│   │   ├── AudioOutput.h
│   │   ├── AudioOutput.cpp
│   │   ├── AudioResampler.h
│   │   └── AudioResampler.cpp
│   │
│   ├── video/
│   │   ├── VideoFrameProvider.h
│   │   ├── VideoFrameProvider.cpp
│   │   ├── VideoRenderer.h
│   │   ├── VideoRenderer.cpp
│   │   ├── VideoScaler.h
│   │   └── VideoScaler.cpp
│   │
│   ├── playlist/
│   │   ├── PlaylistModel.h
│   │   ├── PlaylistModel.cpp
│   │   ├── PlaylistItem.h
│   │   └── PlaylistItem.cpp
│   │
│   └── utils/
│       ├── Logger.h
│       ├── Logger.cpp
│       ├── TimeUtils.h
│       └── ThreadUtils.h
│
├── qml/
│   ├── Main.qml
│   ├── pages/
│   │   └── PlayerPage.qml
│   ├── components/
│   │   ├── VideoView.qml
│   │   ├── ControlBar.qml
│   │   ├── ProgressSlider.qml
│   │   ├── VolumeButton.qml
│   │   └── PlaylistPanel.qml
│   ├── dialogs/
│   │   └── OpenFileDialog.qml
│   └── styles/
│       ├── Theme.qml
│       └── Icons.qml
│
├── resources/
│   ├── icons/
│   ├── images/
│   └── qml.qrc
│
├── third_party/
│   └── ffmpeg/
│       ├── include/
│       └── lib/
│
├── tests/
│   ├── CMakeLists.txt
│   ├── test_packet_queue.cpp
│   └── test_time_sync.cpp
│
└── docs/
    ├── architecture.md
    ├── ffmpeg_pipeline.md
    └── build_ffmpeg.md
```

---

**核心模块职责**

**`PlayerController`**

暴露给 QML 的接口层。

```cpp
Q_INVOKABLE void openFile(const QUrl& url);
Q_INVOKABLE void play();
Q_INVOKABLE void pause();
Q_INVOKABLE void stop();
Q_INVOKABLE void seek(qint64 positionMs);
Q_INVOKABLE void setVolume(float volume);
```

它不直接做解码，只负责调用 `PlayerCore`，并通过 `Q_PROPERTY` 把状态同步给 QML。

---

**`PlayerCore`**

播放器主控模块，负责：

```text
打开媒体
创建解封装线程
创建音频解码线程
创建视频解码线程
控制播放状态
处理 seek
音视频同步
资源释放
```

建议它只处理播放生命周期，不直接写 FFmpeg 细节。

---

**`Demuxer`**

负责 FFmpeg 解封装：

```text
avformat_open_input
avformat_find_stream_info
查找音视频流
读取 AVPacket
分发到 audio/video packet queue
```

---

**`AudioDecoder` / `VideoDecoder`**

分别负责：

```text
从 PacketQueue 取 AVPacket
调用 avcodec_send_packet
调用 avcodec_receive_frame
输出 AVFrame 到 FrameQueue
```

---

**`AudioOutput`**

基于 Qt 音频模块，建议使用 Qt 6 的 `QAudioSink`：

```text
接收 PCM 数据
写入 QIODevice
控制音量
处理暂停/恢复
```

---

**`VideoFrameProvider`**

用于 QML 显示视频帧。

常见方案有两种：

1. 简单方案：`QQuickImageProvider` + 定时刷新。
2. 更好方案：自定义 `QQuickItem` / `QSGTexture` 渲染视频帧。

初期可以先用 `QQuickImageProvider`，后面再升级到自定义渲染。

---

**推荐播放管线**

```text
Media File
   |
   v
Demuxer
   |
   ├── Audio PacketQueue -> AudioDecoder -> AudioResampler -> AudioOutput
   |
   └── Video PacketQueue -> VideoDecoder -> VideoScaler -> VideoFrameProvider -> QML VideoView
```

---

**线程模型**

建议不要把所有播放逻辑塞进 UI 线程。

```text
Main/UI Thread
  ├── QML
  ├── PlayerController
  └── 渲染调度

Demux Thread
  └── 读取 AVPacket

Audio Decode Thread
  └── 解码音频

Video Decode Thread
  └── 解码视频

Audio Output Thread
  └── Qt/QAudioSink 内部处理
```

播放器状态可以统一定义：

```cpp
enum class PlayerState {
    Idle,
    Opening,
    Playing,
    Paused,
    Stopped,
    Buffering,
    Ended,
    Error
};
```

---

**QML 组织建议**

`Main.qml` 只做入口，不堆业务。

```qml
import QtQuick
import QtQuick.Controls
import QSimplePlayer

ApplicationWindow {
    visible: true
    width: 960
    height: 600
    title: "QSimplePlayer"

    PlayerPage {
        anchors.fill: parent
    }
}
```

播放器页面拆成：

```text
PlayerPage.qml
VideoView.qml
ControlBar.qml
ProgressSlider.qml
PlaylistPanel.qml
VolumeButton.qml
```

这样以后换皮肤、改布局、加播放列表都不会影响底层播放逻辑。

---

**CMake 组织建议**

后续可以把源码分组：

```cmake
qt_add_executable(appQSimplePlayer
    main.cpp

    src/player/PlayerController.h
    src/player/PlayerController.cpp
    src/player/PlayerCore.h
    src/player/PlayerCore.cpp

    src/ffmpeg/Demuxer.h
    src/ffmpeg/Demuxer.cpp
)

qt_add_qml_module(appQSimplePlayer
    URI QSimplePlayer
    QML_FILES
        qml/Main.qml
        qml/pages/PlayerPage.qml
        qml/components/VideoView.qml
        qml/components/ControlBar.qml
)
```

FFmpeg 链接建议独立封装：

```cmake
target_include_directories(appQSimplePlayer PRIVATE
    third_party/ffmpeg/include
)

target_link_libraries(appQSimplePlayer PRIVATE
    Qt6::Quick
    Qt6::Multimedia
    avformat
    avcodec
    avutil
    swresample
    swscale
)
```

---

**开发顺序建议**

1. 先整理目录，把 `Main.qml` 移到 `qml/Main.qml`。
2. 创建 `PlayerController`，先做空壳状态切换。
3. QML 接入 `PlayerController`，完成打开文件、播放、暂停按钮逻辑。
4. 集成 FFmpeg，只实现读取媒体信息。
5. 实现音频解码和播放。
6. 实现视频解码和画面显示。
7. 加 seek、进度条、音量、播放列表。
8. 最后优化音视频同步和性能。

另外我注意到当前 `README.md` 显示为乱码，应该是编码不一致导致的。建议后面顺手统一成 UTF-8。