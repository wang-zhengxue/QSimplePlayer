# AI 协助开发顺序

本文基于当前项目实现情况和 [architecture.md](D:/Qt_Projects/QSimplePlayer/docs/architecture.md) 制定后续功能开发顺序，目标是让项目从“界面原型 + 轻量控制器”平滑演进到“可播放、可扩展、可维护”的播放器架构。

## 当前状态

目前项目已经具备以下基础：

1. `main.cpp` 已完成 `PlayerController` 注入和系统文件选择对接。
2. `qml/Main.qml` 与 `qml/pages/PlayerPage.qml` 已形成主界面和播放器交互页面。
3. `src/player/playercontroller.*` 已提供 `open/play/pause/stop/seek/volume/mute/speed` 等 QML 可调用接口。
4. QML 页面已改为主要依赖 `PlayerController` 的 `Q_PROPERTY + NOTIFY` 驱动界面刷新。

目前仍然缺少的核心能力：

1. 还没有真正的 `PlayerCore` 播放核心。
2. 还没有 `PlaylistModel`，当前播放列表仍是 QML 内部静态 `ListModel`。
3. 还没有 FFmpeg 解封装、解码、音频输出、视频渲染链路。
4. `PlayerController` 目前同时承担了“界面桥接”和“部分状态管理”，后续需要收敛职责。

## 总体原则

后续开发应遵循下面三条原则：

1. 先完成分层，再接入复杂播放能力。
2. 先打通音频播放链路，再做视频渲染和同步。
3. UI 层尽量只绑定状态，不直接承载播放核心逻辑。

## 推荐开发顺序

### 1. 先补应用控制层骨架

优先新增以下内容：

1. `src/player/PlayerState.h`
2. `src/player/PlayerCore.h`
3. `src/player/PlayerCore.cpp`

这一阶段目标：

1. 把播放状态统一为 `Idle / Opening / Playing / Paused / Stopped / Buffering / Ended / Error`。
2. 让 `PlayerController` 只负责 QML 交互和状态转发。
3. 把 `openFileUrl()`、`play()`、`pause()`、`stop()`、`seek()` 的真实处理迁移到 `PlayerCore`。

完成标志：

1. QML 只调用 `PlayerController`。
2. `PlayerController` 内部不再承担实际播放流程。
3. 状态更新统一由 `PlayerCore -> PlayerController -> QML` 传递。

### 2. 把播放列表从 QML 静态数据迁到 C++

优先新增以下内容：

1. `src/playlist/PlaylistItem.h`
2. `src/playlist/PlaylistItem.cpp`
3. `src/playlist/PlaylistModel.h`
4. `src/playlist/PlaylistModel.cpp`

这一阶段目标：

1. 替换 `PlayerPage.qml` 中当前静态 `ListModel`。
2. 支持添加文件、删除条目、切换当前项、上一首、下一首。
3. 为后面“打开文件后自动加入播放列表”打基础。

完成标志：

1. 播放列表数据源完全来自 `PlaylistModel`。
2. QML 中不再硬编码示例媒体项。
3. 当前选中项和 `PlayerController` 状态能联动。

### 3. 接入 FFmpeg，但先只做媒体信息读取

优先新增以下内容：

1. `src/ffmpeg/FFmpegContext.*`
2. `src/ffmpeg/Demuxer.*`
3. `src/media/MediaInfo.h`
4. `src/media/MediaSource.*`

这一阶段目标：

1. 能打开真实媒体文件。
2. 能读取媒体基本信息，如时长、音视频流存在性、分辨率、采样率。
3. 把当前 `PlayerController::openFileUrl()` 中仅设置标题和路径的逻辑，升级为“读取真实媒体元数据后再更新界面”。

完成标志：

1. 打开文件后可得到真实 `durationMs`。
2. 能区分音频文件与视频文件。
3. 出错时能返回明确错误状态和日志。

### 4. 优先打通音频播放链路

优先新增以下内容：

1. `src/media/PacketQueue.*`
2. `src/ffmpeg/AudioDecoder.*`
3. `src/audio/AudioResampler.*`
4. `src/audio/AudioOutput.*`

这一阶段目标：

1. 建立 `Demuxer -> AudioDecoder -> AudioResampler -> AudioOutput` 链路。
2. 支持音频文件的播放、暂停、停止。
3. 让音量和静音控制真正作用到输出设备。

为什么先做音频：

1. 音频链路比视频渲染更容易验证。
2. 先打通音频可以尽早验证线程模型、状态流转、FFmpeg 集成是否稳定。

完成标志：

1. 可播放常见音频文件。
2. `play/pause/stop/volume/mute` 行为真实有效。
3. `positionMs` 可以随播放推进。

### 5. 再做视频解码和画面显示

优先新增以下内容：

1. `src/ffmpeg/VideoDecoder.*`
2. `src/video/VideoScaler.*`
3. `src/video/VideoFrameProvider.*`
4. `qml/components/VideoView.qml`

这一阶段目标：

1. 建立 `Demuxer -> VideoDecoder -> VideoScaler -> VideoFrameProvider -> QML` 链路。
2. 先采用 `architecture.md` 建议的简单方案，优先实现可显示画面。
3. 后续再视性能情况升级到更底层的自定义渲染。

完成标志：

1. 能显示视频首帧和连续画面。
2. 暂停时画面停留，停止时画面重置。
3. 音视频文件在界面中都能正确表现。

### 6. 完成进度条、seek、倍速和时间同步

这一阶段目标：

1. 让 `seek()` 不只是更新数值，而是真正驱动播放核心跳转。
2. 让进度条显示来自真实播放进度。
3. 让倍速控制作用到解码/播放链路。
4. 建立基础的音视频同步策略。

优先顺序：

1. 先做音频时间基准。
2. 再让视频按音频时钟同步。
3. 最后优化 seek 后的缓冲和恢复体验。

完成标志：

1. 拖动进度条可以正确跳转。
2. 倍速播放不会立刻破坏状态机。
3. 视频播放时不会明显失步。

### 7. 拆分 QML 组件，收敛页面职责

建议按 `architecture.md` 拆分：

1. `qml/components/VideoView.qml`
2. `qml/components/ControlBar.qml`
3. `qml/components/ProgressSlider.qml`
4. `qml/components/VolumeButton.qml`
5. `qml/components/PlaylistPanel.qml`

这一阶段目标：

1. 缩小 `PlayerPage.qml` 体积。
2. 让控制栏、列表区、视频显示区职责清晰。
3. 为后续皮肤调整、布局适配、状态细化留出空间。

完成标志：

1. `PlayerPage.qml` 只负责页面装配。
2. 业务逻辑不分散在多个视觉组件里。
3. 界面变更不会影响播放核心。

### 8. 最后补配置、日志和测试

优先新增以下内容：

1. `app/AppConfig.*`
2. `app/AppContext.*`
3. `src/utils/Logger.*`
4. `tests/` 下基础单元测试

这一阶段目标：

1. 保存最近打开目录、音量、静音、倍速等设置。
2. 统一 FFmpeg、播放状态、错误信息日志输出。
3. 为 `PacketQueue`、时间同步、状态流转建立基础测试。

完成标志：

1. 重启应用后能恢复部分用户设置。
2. 出问题时日志可用于快速定位。
3. 核心非 UI 逻辑具备最基本的自动化测试。

## 不建议现在优先做的事情

以下内容不建议在当前阶段提前投入：

1. 不要先做复杂皮肤和动画优化。
2. 不要先做自定义高性能视频渲染。
3. 不要在没有 `PlayerCore` 的前提下继续把功能堆进 `PlayerController`。
4. 不要在静态 QML 播放列表上继续加复杂交互。

## 建议的最近三步

如果按最稳妥的节奏推进，建议接下来按下面三步开始：

1. 新建 `PlayerState` 和 `PlayerCore`，完成控制层解耦。
2. 新建 `PlaylistModel`，替换 `PlayerPage.qml` 里的静态播放列表。
3. 接入 FFmpeg 媒体信息读取，让打开文件后能得到真实时长和流信息。

这三步完成后，项目就会从“UI 原型”进入“真实播放器骨架”阶段，后续再接音频和视频链路会顺畅很多。
