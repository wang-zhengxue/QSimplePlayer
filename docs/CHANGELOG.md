# 更新日志

本文档记录 QSimplePlayer 项目的所有重要变更。

格式基于 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/)，
版本号遵循 [语义化版本](https://semver.org/lang/zh-CN/)。

## [Unreleased]

### Added
- 集成 FFmpeg 解码库
- 音频播放核心
- 视频渲染管线
- 播放列表支持
- 音量与速度调节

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

[Unreleased]: https://github.com/your-repo/QSimplePlayer/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/your-repo/QSimplePlayer/releases/tag/v0.1.0
