# QSimplePlayer

一个基于 **Qt 6.8 + QML + FFmpeg** 的简易音视频播放器。

## 项目简介

QSimplePlayer 是一款轻量级的跨平台音视频播放器，采用 Qt 6.8 框架和 QML 构建现代化用户界面，底层基于 FFmpeg 实现音视频解码与播放功能。

## 技术栈

| 技术        | 版本     | 说明              |
|------------|----------|-------------------|
| Qt         | 6.8+     | 跨平台应用框架      |
| QML        | -        | 声明式 UI 语言      |
| FFmpeg     | -        | 音视频解码核心       |
| CMake      | 3.16+    | 构建系统            |
| C++        | 17       | 核心逻辑语言         |

## 功能特性

- 🎵 音频播放
- 🎬 视频播放
- 📁 本地文件加载
- 🎮 播放控制（播放/暂停/停止/进度拖动）
- 🔊 音量控制
- 📋 播放列表管理

## 构建指南

### 环境要求

- **Qt 6.8** 或更高版本（需包含 `QtQuick` 模块）
- **CMake** 3.16+
- **FFmpeg** 开发库
- 支持 C++17 的编译器（GCC/MinGW/MSVC/Clang）

### 克隆项目

```bash
git clone <repo-url>
cd QSimplePlayer
```

### 使用 Qt Creator 构建

1. 打开 Qt Creator
2. 点击「文件」→「打开文件或项目」，选择 `CMakeLists.txt`
3. 选择对应的构建套件（Kit），例如 `Desktop Qt 6.8.3 MinGW 64-bit`
4. 点击「构建」→「运行」

### 命令行构建

```bash
# 配置
cmake -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.8.x/gcc_64

# 构建
cmake --build build

# 运行
./build/appQSimplePlayer
```

## 项目结构

```
QSimplePlayer/
├── CMakeLists.txt        # CMake 构建配置
├── main.cpp              # 应用入口
├── Main.qml              # 主 QML 界面
├── .gitignore            # Git 忽略规则
├── .qtcreator/           # Qt Creator 项目配置
└── build/                # 构建输出目录
```

## 开发计划

- [ ] 集成 FFmpeg 解码库
- [ ] 实现音频播放核心
- [ ] 实现视频渲染管线
- [ ] 完善 QML 播放器界面
- [ ] 播放控制功能（播放/暂停/进度条）
- [ ] 播放列表支持
- [ ] 音量与速度调节

## 许可证

本项目仅供学习与交流使用，请遵守相关音视频编解码库的许可协议。

---

⚙️ 使用 [Qt Creator](https://www.qt.io/product/development-tools) 与 [Claude Code](https://claude.com/claude-code) 开发