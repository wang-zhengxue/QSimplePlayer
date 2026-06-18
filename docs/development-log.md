# QSimplePlayer 开发日志

本文档记录 QSimplePlayer 项目的阶段性开发过程与关键演进节点。

> 说明：当前仓库内缺少逐日提交记录与完整历史日志，本文件根据 `docs/CHANGELOG.md`、现有源码结构与当前已实现功能进行补记，重点反映已经落地的开发成果与后续演进方向。

## 2026-06-08 项目初始化

### 本阶段完成

- 新建项目基础骨架，使用 Qt 6.8、C++17 与 CMake 组织工程。
- 建立 `main.cpp` 应用入口，通过 `QQmlApplicationEngine` 加载 `QSimplePlayer` QML 模块。
- 新增 `qml/Main.qml` 主窗口，完成最初的界面挂载。
- 补充 `README.md`、`.gitignore` 与 `docs/architecture.md` 等基础文档。

### 阶段产出

- 工程具备可编译、可启动的基础结构。
- 明确了 QML UI 层、控制层与播放器核心的分层思路。

## 2026-06-08 界面与控制层重构

### 本阶段完成

- 重构页面结构，将主界面拆分为 `qml/pages/PlayerPage.qml`。
- 新增 `PlayerController`，作为 QML 与底层能力之间的桥接对象。
- 在 `main.cpp` 中通过 `setContextProperty("playerController", ...)` 将控制器暴露给界面层。
- 调整窗口标题、布局与页面组织方式，为后续播放器交互预留接口。

### 阶段产出

- UI 与业务逻辑开始解耦，后续可以围绕 `PlayerController` 持续扩展。
- QML 页面从演示界面过渡到播放器主界面雏形。

## 2026-06-18 播放状态模型与控制能力落地

### 本阶段完成

- 补齐 `PlayerCore`，统一维护媒体标题、副标题、媒体地址、播放状态、状态文案、静音、音量、倍速、播放进度与总时长等属性。
- 补充 `openFileUrl()`、`play()`、`pause()`、`stop()`、`seek()`、`setVolume()`、`setMuted()`、`setPlaybackSpeed()` 与 `clearMedia()` 等核心控制接口。
- 新增 `PlayerTypes::PlayerState` 状态枚举与状态文本映射，使 QML 层可以直接感知播放器当前状态。
- 补充异常分支处理，例如无效媒体地址、未打开媒体时执行播放、暂停、停止等情况的状态反馈。

### 阶段产出

- 播放器已具备一套完整的“状态 + 控制命令”数据模型。
- QML 页面可以直接绑定核心状态，减少界面层重复判断逻辑。

## 2026-06-18 播放列表模型接入

### 本阶段完成

- 新增 `PlaylistItem` 与 `PlaylistModel`，使用 `QAbstractListModel` 封装播放列表数据。
- 暴露 `count`、`currentIndex` 等属性，并提供 `title`、`source`、`durationMs` 等角色数据给 QML 使用。
- 补充 `appendUrl()`、`indexOfUrl()`、`removeAt()`、`clear()`、`setCurrentIndex()` 等列表操作。
- 在 `PlayerController` 中接入播放列表能力，支持新媒体加入播放列表并自动选中。
- 在 `PlayerController` 中接入播放列表能力，支持按索引激活媒体与上一首、下一首循环切换。
- 在 `PlayerController` 中接入播放列表能力，支持删除当前项后自动修正当前索引，并在清空列表时同步清理当前媒体状态。
- 添加示例媒体数据，便于界面联调与交互验证。

### 阶段产出

- 项目从“单文件控制界面”升级为“带播放列表的播放器界面”。
- 控制层已经具备列表驱动的媒体切换基础。

## 2026-06-18 播放器界面样式升级

### 本阶段完成

- 重写 `qml/pages/PlayerPage.qml`，将界面风格迁移为参考 Qt 官方多媒体播放器示例的控制布局。
- 新增统一的按钮、文字按钮与滑块组件，形成页面内部的轻量组件化结构。
- 完成顶部媒体标题、状态与打开文件入口的布局组织。
- 完成中央预览占位区与播放状态展示区域的布局组织。
- 完成底部进度条、倍速控制、播放控制与音量控制区域的布局组织。
- 完成桌面端侧边播放列表与紧凑布局下移动端列表区域的布局组织。
- 支持紧凑布局切换，在较窄窗口宽度下自动调整页面结构。
- 将播放、暂停、停止、拖动进度、调节音量、静音切换、倍速切换与播放列表选择等操作全部接入 `PlayerController`。

### 阶段产出

- 当前界面已从简单页面升级为具备完整播放器交互框架的主工作台。
- 后续只需继续接入真实媒体解码与视频渲染能力，即可逐步从原型过渡到可用播放器。

## 2026-06-18 FFmpeg 媒体解析与原生播放链路接入

### 本阶段完成

- 在 `CMakeLists.txt` 中正式接入 FFmpeg 头文件、导入库与运行时 DLL，补充 `avformat`、`avcodec`、`avutil`、`swscale`、`swresample` 等依赖。
- 在 `PlayerCore` 中补充基于 FFmpeg 的媒体打开与元数据读取流程，支持读取封装格式、时长、码率、音视频流信息，并输出到日志。
- 将原有的模拟播放状态流替换为真实播放链路，使用 FFmpeg 完成解封装、音视频解码、视频像素格式转换与音频重采样。
- 新增 `src/video/VideoFrameProvider`，通过 `QQuickImageProvider` 向 QML 提供解码后的视频帧图像。
- 在 `main.cpp` 与 `PlayerController` 中补充视频帧提供器接线，将视频帧刷新状态暴露给界面层。
- 在 `qml/pages/PlayerPage.qml` 中将原有的视频预览占位区改为实际视频画面显示区域，并保留空态提示与底部媒体状态信息。
- 在 Windows 平台下通过 `waveOut` 接入基础音频输出，实现不依赖 `Qt Multimedia` 的原生音频播放。
- 保持播放、暂停、停止、seek、音量、静音、倍速与进度更新等现有控制接口继续生效，并接入真实播放过程。

### 阶段产出

- 项目已从“只读取媒体信息的播放器原型”升级为“可进行基础音视频播放的 FFmpeg 播放器”。
- 视频显示链路与音频输出链路均已打通，QML 页面不再只展示静态占位内容。
- 当前实现已符合 `Qt Quick + QML + FFmpeg` 的总体技术路线，未引入 `Qt Multimedia` 播放模块。

## 当前阶段总结

### 已完成的核心能力

- Qt/QML 工程骨架与模块加载。
- `PlayerController` 控制桥接层。
- `PlayerCore` 播放状态、媒体解析与基础播放接口。
- `PlaylistModel` 播放列表模型。
- `VideoFrameProvider` 视频帧提供器。
- 面向桌面与紧凑布局的播放器主界面。
- 基于 FFmpeg 的基础音视频播放链路。

### 尚待推进的方向

- 拆分 demux、音频解码、视频解码等线程，补齐更清晰的播放线程模型。
- 增加 `PacketQueue`、`FrameQueue` 等中间层，提升播放稳定性与可维护性。
- 优化音视频同步策略，减少当前基础实现中的时钟漂移与阻塞式等待。
- 将视频显示从 `QQuickImageProvider` 逐步升级为更高性能的自定义渲染方案。
- 增加播放列表持久化、错误提示优化与更多播放控制细节。
