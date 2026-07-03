# Repository Guidelines

## Project Structure & Module Organization

This repository is a Qt 6.8 + QML media player prototype. Core C++ code lives in `src/`: `src/player/` contains playback state and FFmpeg-backed media inspection, `src/playlist/` contains playlist data models, and `src/common/` holds shared generated headers such as version info. QML UI files live in `qml/`, with page components in `qml/pages/` and icons in `qml/assets/`. Design and project history documents are stored in `docs/`. Build output should stay under `build/`.

## Build, Test, and Development Commands

- `D:\Qt\Tools\CMake_64\bin\cmake.exe --preset Desktop_Qt_6_8_3_MinGW_64_bit-Debug`
  Configures the project with the Qt 6.8.3 MinGW preset from `CMakePresets.json`.
- `D:\Qt\Tools\CMake_64\bin\cmake.exe --build --preset Desktop_Qt_6_8_3_MinGW_64_bit-Debug`
  Builds `appQSimplePlayer.exe` and copies required FFmpeg DLLs.
- Run the built app from `build/Desktop_Qt_6_8_3_MinGW_64_bit-Debug/` inside Qt Creator or from the terminal to verify media metadata loading.

## Coding Style & Naming Conventions

Use C++17 and existing Qt idioms. Keep C++ indentation at 4 spaces and QML indentation at 4 spaces. Use `PascalCase` for classes (`PlayerController`), `camelCase` for methods and properties (`openFileUrl`, `mediaSubtitle`), and lowercase file names for C++ implementation files already established in this repo (`playercore.cpp`). Keep QML component names descriptive (`PlayerPage.qml`).

All team communication and review discussion should be in Chinese. Code comments should also be written in Chinese, and they should be detailed enough to explain non-obvious logic, state transitions, FFmpeg handling, and UI-control interactions.

Prefer Qt framework facilities over native C++ or platform APIs whenever a Qt solution is available. For example, use `QThread`, Qt containers, Qt I/O, and Qt synchronization/event mechanisms before reaching for `std::thread`, raw STL concurrency primitives, or Win32-specific helpers. Only fall back to native or platform APIs when Qt does not provide a suitable option or when the lower-level dependency is essential to the playback pipeline.

## Documentation
- development-log.md开发实现顺序从上往下是从新到旧

## Commenting Guidelines
- 注释详细
- 使用中文注释

## Testing Guidelines

There is no dedicated automated test suite yet. For now, validate changes by building successfully and manually checking key flows: opening a media file, reading metadata, playlist switching, and QML state updates. When adding tests later, prefer Qt Test-based unit tests under a new `tests/` directory and name files like `tst_playercore.cpp`.

## Commit & Pull Request Guidelines

Git history was not available in the current environment, so follow a clear, conventional style: short imperative commit subjects, for example `Add FFmpeg media info parsing` or `Refine PlayerPage playlist layout`. Keep one logical change per commit when possible.

Pull requests should include a short summary, affected modules, manual verification steps, and screenshots for QML UI changes. If FFmpeg integration or playback behavior changes, mention the sample media used and the observed output.
