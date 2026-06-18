# QSimplePlayer 更新日志

本文档记录 QSimplePlayer 项目的所有重要变更。

格式基于 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/)，
版本号遵循 [语义化版本](https://semver.org/lang/zh-CN/)。

## [Unreleased]

### Added
- 为播放器新增 `VideoFrameProvider`，通过 `QQuickImageProvider` 向 QML 提供 FFmpeg 解码后的视频帧
- 为项目新增 `swscale`、`swresample` 与 `winmm` 相关构建链接与运行时依赖复制配置

### Changed
- `PlayerCore` 从仅维护状态的原型实现扩展为真实播放核心，支持 FFmpeg 解封装、音视频解码、视频格式转换与音频重采样
- `PlayerCore::openFileUrl()` 由模拟媒体加载改为真实读取媒体信息，并打印封装格式、时长、码率与流信息
- `PlayerController` 与 `main.cpp` 补充视频帧提供器接线，将视频帧刷新状态暴露给 QML
- `PlayerPage.qml` 将中央预览占位区替换为实际视频画面显示区域，并保留空态提示与媒体状态栏
- 项目播放链路调整为 `Qt Quick + QML + FFmpeg` 原生实现，未使用 `Qt Multimedia` 播放模块
- Windows 平台下新增基于 `waveOut` 的基础音频输出能力

## [0.1.1] - 2026-06-18

### Added
- 新增 `PlayerCore`，统一管理媒体标题、副标题、媒体地址、播放状态、状态文案、静音、音量、倍速、播放进度与总时长等属性
- 新增 `PlayerTypes::PlayerState` 播放状态枚举，供 C++ 与 QML 之间共享状态
- 新增 `PlaylistItem` 与 `PlaylistModel`，使用 `QAbstractListModel` 提供播放列表数据模型
- 为 `PlaylistModel` 新增 `title`、`source`、`durationMs` 等角色数据，支持 QML 直接绑定列表内容
- 为 `PlayerController` 新增播放列表管理接口，支持追加媒体、按索引激活、相对切换、删除条目与清空列表
- 为播放器页面新增统一的按钮、文字按钮与滑块组件，形成轻量组件化结构

### Changed
- 将项目版本更新为 `0.1.1`
- `PlayerController` 从空壳控制器扩展为完整桥接层，向 QML 暴露媒体信息、播放状态、音量、静音、倍速、进度与播放列表
- `PlayerCore` 补充 `openFileUrl()`、`play()`、`pause()`、`stop()`、`seek()`、`setVolume()`、`setMuted()`、`setPlaybackSpeed()` 与 `clearMedia()` 等控制接口
- `PlayerCore` 补充错误场景状态反馈，例如无效媒体地址、未打开媒体时触发播放、暂停、停止等情况
- `PlayerPage.qml` 重写为完整播放器界面，包含顶部信息区、中央预览占位区、底部控制区与播放列表区
- 页面控制逻辑已接入 `PlayerController`，支持播放、暂停、停止、进度拖动、音量调节、静音切换、倍速切换与播放列表切换
- 新增紧凑布局适配，在较窄窗口宽度下自动调整播放列表与控制区布局
- 在 `PlayerController` 中加入示例媒体列表，便于界面联调与交互验证

## [0.1.0] - 2026-06-08

### Added
- 项目初始化，CMake 构建系统（Qt 6.8 + C++17）
- `main.cpp` 应用入口，通过 `QQmlApplicationEngine` 加载 QML 模块
- `Main.qml` 主界面窗口（640×480，"Hello World"）
- QML 模块 URI 注册为 `QSimplePlayer`
- README.md 项目说明文档
- `.gitignore` 忽略规则

### Changed
- 界面风格调整，优化窗口标题与布局
- 重构项目结构，新增 `PlayerPage.qml` 页面组件
- 实现 `PlayerController` C++ 空壳类，为播放器控制接口做准备
- 添加 `docs/architecture.md` 架构设计文档

[Unreleased]: https://github.com/your-repo/QSimplePlayer/compare/v0.1.1...HEAD
[0.1.1]: https://github.com/your-repo/QSimplePlayer/releases/tag/v0.1.1
[0.1.0]: https://github.com/your-repo/QSimplePlayer/releases/tag/v0.1.0
