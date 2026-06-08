# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## 项目概述

基于 Qt 6.8 + QML + FFmpeg 的简易跨平台音视频播放器。当前处于项目初始化阶段，仅包含 Qt Quick 模板代码，FFmpeg 集成待开发。

## 构建命令

```bash
# 配置 (Debug, Ninja 生成器)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=<Qt6.8安装路径>

# 构建
cmake --build build

# 运行
./build/appQSimplePlayer
```

## 开发环境

- **IDE**: Qt Creator 19.0.0+
- **Kit**: `Desktop Qt 6.8.3 MinGW 64-bit`
- **构建目录**: `build/Desktop_Qt_6_8_3_MinGW_64_bit-Debug/`
- **生成器**: Ninja（多线程构建）
- **编码**: UTF-8，缩进 4 空格（spaces-for-tabs），无 BOM

## 架构

```
main.cpp              → 应用入口，QGuiApplication + QQmlApplicationEngine
Main.qml              → QML 主界面，由模块 URI 加载
CMakeLists.txt        → qt_add_executable + qt_add_qml_module
```

- **应用入口** ([main.cpp](main.cpp)): 创建 `QGuiApplication`，通过 `QQmlApplicationEngine` 从模块 URI `QSimplePlayer` 加载 `Main.qml`。当前无自定义 C++ 类型注册。
- **QML 模块** ([Main.qml](Main.qml)): 顶层 `Window`，尺寸 640×480，标题 "Hello World"，由 `qt_add_qml_module` 注册为 URI `QSimplePlayer`。
- **CMake 构建** ([CMakeLists.txt](CMakeLists.txt)): 使用 `qt_standard_project_setup(REQUIRES 6.8)`，当前仅链接 `Qt6::Quick`。编译器标准为 C++17（`CMAKE_CXX_STANDARD_REQUIRED ON`）。

## 技术方向

- **UI**: QML/Qt Quick 声明式界面
- **解码核心**: FFmpeg（libavcodec/libavformat/libswscale/libswresample），通过 C++ 封装后向 QML 暴露
- **音视频同步**: 基于时间戳的 A/V 同步
- **渲染**: QML `VideoOutput` 或自定义 QQuickFramebufferObject 渲染视频帧
- **音频输出**: Qt Multimedia `QAudioSink` 或直接使用 SDL2/PortAudio

## 代码规范

- 新 C++ 类: 头文件与源文件分离，使用 `Q_OBJECT` 宏，暴露给 QML 的属性使用 `Q_PROPERTY`
- QML 文件: 放置在项目根目录并在 `CMakeLists.txt` 的 `QML_FILES` 中注册
- 缩进: 4 空格，不使用 Tab
- CMake 变量: 使用 `qt_*` 前缀的 Qt6 专用命令