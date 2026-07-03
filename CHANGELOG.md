# QSimplePlayer 更新日志

本文档记录 QSimplePlayer 项目的所有重要变更。

## [Unreleased]

## [0.1.2] - 2026-06-25

### Added
- 新增 `DemuxWorker`、`DecodeWorker` 与 `OutputWorker`，将播放主链路拆分为 demux、解码与输出协作模型
- 新增 `PacketQueue` 与 `FrameQueue`，分别承接数据包流转与解码帧流转，支持 flush、finished 与 abort 等控制语义
- 新增 `PlaybackSession` 会话级资源容器，用于集中管理播放轮次中的 FFmpeg 上下文、队列与平台输出对象
- 新增 `AudioOutput`，统一封装 Windows `waveOut` 音频设备打开、缓冲提交、回收与 reset 逻辑
- 新增 `AudioResampler`，统一封装音频重采样上下文、输出声道格式与采样转换流程
- 新增 `VideoScaler`，统一封装视频帧像素格式转换与缩放逻辑
- 新增 `VideoFrameItem`，通过自定义 `QQuickItem` 与 `QSGTexture` 渲染视频帧，作为更贴近 Qt Quick Scene Graph 的显示承载层
- 保留 `VideoFrameProvider` 作为当前视频帧共享与过渡接线层，同时继续支持 `QQuickImageProvider` 能力
- 为项目新增 `swscale`、`swresample` 与 `winmm` 相关构建链接与运行时依赖复制配置

### Changed
- `PlayerCore` 从仅维护状态的原型实现继续演进为真实播放核心，支持 FFmpeg 解封装、音视频解码、视频格式转换、音频重采样与线程化输出调度
- `PlayerCore::openFileUrl()` 由模拟媒体加载改为真实读取媒体信息，并打印封装格式、时长、码率与流信息
- 播放线程模型从早期串行 worker 演进为 demux / 音频解码 / 视频解码 / 音频输出 / 视频输出分工更清晰的多线程结构
- seek、stop、flush 与播放结束回收流程改为围绕队列和工作线程协作推进，降低音频阻塞直接拖慢视频处理链路的风险
- 播放时钟策略调整为优先参考音频流时钟，减少音视频同步漂移
- 播放结束回调补充运行代次保护，避免过期线程回调污染当前播放轮次状态
- `playercore.cpp` 内原先堆叠的内部类与 FFmpeg 处理逻辑已经拆分到 `src/media/` 与 `src/platform/`，目录结构与模块边界更清晰
- `main.cpp` 与 `PlayerController` 补充视频帧提供器接线，并向 QML 同时暴露 `playerController` 与 `videoFrameProvider`
- `PlayerPage.qml` 将中央预览区从静态占位和纯图片式展示继续升级为 `VideoFrameItem` 驱动的视频渲染区域，同时保留空态提示与媒体状态栏
- 项目播放链路调整为 `Qt Quick + QML + FFmpeg` 原生实现，未使用 `Qt Multimedia` 播放模块
- Windows 平台下的音频输出从直接耦合播放逻辑改为由独立 `AudioOutput` 中间层统一承接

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
