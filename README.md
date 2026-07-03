# QSimplePlayer

一个基于 **Qt 6.8 + Qt Quick/QML + FFmpeg** 的音视频播放器原型项目，当前重点在于播放器主链路、线程模型和视频渲染路径的持续收敛。

## 项目简介

QSimplePlayer 使用 Qt Quick/QML 构建界面，使用 FFmpeg 负责媒体探测、解封装、音视频解码、视频像素格式转换与音频重采样，并在 Windows 平台通过 `waveOut` 完成基础音频输出。

当前仓库已经不再是只展示界面的原型，而是具备以下能力的可运行播放器雏形：

- 打开本地媒体文件并读取基础媒体信息
- 播放、暂停、停止、seek、音量、静音与倍速控制
- 播放列表管理与列表内切换
- 基于多线程 worker 的 demux / decode / output 播放主链路
- 基于 `VideoFrameItem + QSGTexture` 的自定义视频渲染路径

## 当前状态

- 当前项目版本：`0.1.2`
- UI 技术路线：`Qt Quick + QML`
- 播放技术路线：`FFmpeg + 自定义音频输出 + 自定义视频渲染`
- 当前未接入：`Qt Multimedia` 播放模块
- 当前自动化测试状态：暂无独立测试目录，主要依赖构建验证与手动播放验证

## 技术栈

| 技术 | 版本/要求 | 说明 |
| --- | --- | --- |
| Qt | 6.8.x | QML UI、对象模型、线程与应用框架 |
| Qt Quick / QML | Qt 6.8.x | 播放器页面与自定义视频项承载 |
| FFmpeg | 7.x 共享库 | 媒体探测、解封装、解码、重采样、缩放 |
| CMake | 3.22+ | 工程配置与构建 |
| C++ | C++17 | 播放核心与平台封装 |
| Windows waveOut | WinMM | 当前基础音频输出实现 |

## 已实现功能

- 本地媒体文件打开
- 媒体标题、副标题、源地址、状态文案展示
- 播放 / 暂停 / 停止
- 进度拖动与基础 seek
- 音量调节、静音切换、倍速调节
- 播放列表追加、激活、相对切换、删除与清空
- 视频帧显示与空态占位
- 紧凑布局适配

## 目录结构

```text
QSimplePlayer/
├── CMakeLists.txt                # CMake 构建入口
├── main.cpp                      # 应用入口、QML 上下文接线与视频帧提供器注册
├── CHANGELOG.md                  # 变更日志
├── README.md                     # 项目说明
├── docs/
│   ├── architecture.md           # 架构说明
│   ├── development-log.md        # 开发日志
│   └── next-steps.md             # 后续计划
├── qml/
│   ├── Main.qml                  # QML 模块入口
│   ├── pages/PlayerPage.qml      # 播放器主页面
│   └── assets/media-controls/    # 播放控制图标资源
└── src/
    ├── common/                   # 版本头模板等公共内容
    ├── player/                   # PlayerCore、PlayerController、状态定义
    ├── playlist/                 # 播放列表模型
    ├── media/                    # demux / decode / output worker 与队列、中间会话对象
    └── platform/                 # 音频输出、重采样、视频缩放、视频帧提供器与视频帧项
```

## 核心模块说明

### `src/player`

- `PlayerController`：QML 暴露门面，统一转发播放控制、状态和播放列表能力
- `PlayerCore`：播放器核心控制类，负责媒体打开、状态流转、线程拉起与回收
- `PlayerState`：播放状态枚举与状态语义定义

### `src/media`

- `DemuxWorker`：负责读包、分发音视频包与处理 seek
- `DecodeWorker`：负责音频/视频解码
- `OutputWorker`：负责音频输出节奏控制与视频帧投递显示
- `PacketQueue` / `FrameQueue`：负责包和帧的线程安全流转
- `PlaybackSession`：一次播放生命周期内的共享资源容器
- `ffmpegutils`：FFmpeg 相关辅助能力

### `src/platform`

- `AudioOutput`：基于 `waveOut` 的音频输出封装
- `AudioResampler`：音频重采样封装
- `VideoScaler`：视频像素格式转换与缩放封装
- `VideoFrameProvider`：当前共享视频帧缓存与过渡接线层
- `VideoFrameItem`：基于 `QQuickItem + QSGTexture` 的视频显示项

## 构建环境要求

当前仓库默认面向 **Windows + Qt 6.8.3 + MinGW 64-bit + FFmpeg 共享库** 开发。

需要准备：

- Qt 6.8.x，且包含 `Qt Quick`
- CMake 3.22 或更高版本
- 支持 C++17 的编译器
- FFmpeg 共享库开发包

默认 CMake 配置里使用以下 FFmpeg 根目录：

```text
D:/ffmpeg/ffmpeg-7.0.2-full_build-shared
```

如果你的 FFmpeg 不在这个目录，需要在配置时覆盖 `FFMPEG_ROOT`。

## 构建方式

### 使用仓库内预设构建

```powershell
D:\Qt\Tools\CMake_64\bin\cmake.exe --preset Desktop_Qt_6_8_3_MinGW_64_bit-Debug
D:\Qt\Tools\CMake_64\bin\cmake.exe --build --preset Desktop_Qt_6_8_3_MinGW_64_bit-Debug
```

构建完成后，可执行文件位于：

```text
build/Desktop_Qt_6_8_3_MinGW_64_bit-Debug/
```

### 手动指定 FFmpeg 根目录构建

```powershell
cmake -B build -S . -DFFMPEG_ROOT=D:/ffmpeg/ffmpeg-7.0.2-full_build-shared

cmake --build build
```

## 运行与验证

推荐从 Qt Creator 或构建输出目录直接启动程序，重点手动验证以下流程：

- 打开本地音视频文件
- 媒体信息是否正常显示
- 播放 / 暂停 / 停止是否正常
- 拖动进度条后是否能继续播放
- 音量、静音、倍速是否生效
- 播放列表切换是否正常
- 视频画面是否能持续刷新，音频是否能连续输出

## 当前限制

- 当前音频输出实现基于 Windows `waveOut`，跨平台输出层尚未抽象完成
- 当前仍处于播放器主链路持续收敛阶段，seek、flush、结束回收与复杂同步场景仍需继续打磨
- 现阶段以手动验证为主，尚未补齐 Qt Test 自动化测试
- 视频渲染路径已经切到自定义 `VideoFrameItem`，但渲染线程协作与性能细节仍有继续优化空间

## 相关文档

- [架构说明](docs/architecture.md)
- [开发日志](docs/development-log.md)
- [后续计划](docs/next-steps.md)
- [更新日志](CHANGELOG.md)

## 许可证

本项目当前主要用于学习、实验与架构演进验证。使用时请同时关注 Qt、FFmpeg 及相关依赖库各自的许可证要求。
