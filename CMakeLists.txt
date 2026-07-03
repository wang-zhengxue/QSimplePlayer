cmake_minimum_required(VERSION 3.22)

project(QSimplePlayer VERSION 0.1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(QT_QML_GENERATE_QMLLS_INI ON)
set(CMAKE_BUILD_TYPE Debug)
# 这三个设置是 Qt 项目的核心，用于自动处理 moc、ui 和资源文件
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# 生成版本头文件
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/src/common/version.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/src/common/version.h
    @ONLY
)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick)

qt_standard_project_setup(REQUIRES 6.8)

# 统一按 UTF-8 解析源码，避免 MinGW 在本地代码页环境下误读中文注释和中文字面量。
if(MSVC)
    add_compile_options(/utf-8)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()

set(FFMPEG_ROOT "D:/ffmpeg/ffmpeg-7.0.2-full_build-shared" CACHE PATH "FFmpeg root directory")

if(NOT EXISTS "${FFMPEG_ROOT}/include/libavformat/avformat.h")
    message(FATAL_ERROR "FFmpeg headers not found under ${FFMPEG_ROOT}/include")
endif()

if(MINGW)
    set(FFMPEG_LIBRARIES
        "${FFMPEG_ROOT}/lib/libavformat.dll.a"
        "${FFMPEG_ROOT}/lib/libavcodec.dll.a"
        "${FFMPEG_ROOT}/lib/libavutil.dll.a"
        "${FFMPEG_ROOT}/lib/libswscale.dll.a"
        "${FFMPEG_ROOT}/lib/libswresample.dll.a"
    )
else()
    set(FFMPEG_LIBRARIES
        "${FFMPEG_ROOT}/lib/avformat.lib"
        "${FFMPEG_ROOT}/lib/avcodec.lib"
        "${FFMPEG_ROOT}/lib/avutil.lib"
        "${FFMPEG_ROOT}/lib/swscale.lib"
        "${FFMPEG_ROOT}/lib/swresample.lib"
    )
endif()

qt_add_executable(appQSimplePlayer
    main.cpp
    src/player/playerstate.h
    src/platform/audiooutput.h src/platform/audiooutput.cpp
    src/platform/audioresampler.h src/platform/audioresampler.cpp
    src/platform/videoscaler.h src/platform/videoscaler.cpp
    src/media/ffmpegutils.h src/media/ffmpegutils.cpp
    src/media/framequeue.h src/media/framequeue.cpp
    src/media/packetqueue.h src/media/packetqueue.cpp
    src/media/playbacksession.h
    src/media/demuxworker.h src/media/demuxworker.cpp
    src/media/decodeworker.h src/media/decodeworker.cpp
    src/media/outputworker.h src/media/outputworker.cpp
    src/player/playercore.h src/player/playercore.cpp
    src/player/playercontroller.h src/player/playercontroller.cpp
    src/platform/videoframeprovider.h src/platform/videoframeprovider.cpp
    src/playlist/playlistitem.h
    src/playlist/playlistmodel.h src/playlist/playlistmodel.cpp
)

qt_add_qml_module(appQSimplePlayer
    URI QSimplePlayer
    QML_FILES
        qml/Main.qml
        qml/pages/PlayerPage.qml
    SOURCES
        src/platform/videoframeitem.h
        src/platform/videoframeitem.cpp
    RESOURCES
        qml/assets/media-controls/Add_file.svg
        qml/assets/media-controls/Mute_Icon.svg
        qml/assets/media-controls/Next_Icon.svg
        qml/assets/media-controls/Play_Icon.svg
        qml/assets/media-controls/Playlist_Icon.svg
        qml/assets/media-controls/Previous_Icon.svg
        qml/assets/media-controls/Rate_Icon.svg
        qml/assets/media-controls/Stop_Icon.svg
        qml/assets/media-controls/Volume_Icon.svg
)

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
set_target_properties(appQSimplePlayer PROPERTIES
#    MACOSX_BUNDLE_GUI_IDENTIFIER com.example.appQSimplePlayer
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

# 让编译器能找到生成的头文件
target_include_directories(appQSimplePlayer PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/src/common
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform
    "${FFMPEG_ROOT}/include"
)

target_link_libraries(appQSimplePlayer
    PRIVATE
        Qt6::Quick
        ${FFMPEG_LIBRARIES}
        winmm
)

add_custom_command(TARGET appQSimplePlayer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${FFMPEG_ROOT}/bin/avformat-61.dll"
        "${FFMPEG_ROOT}/bin/avcodec-61.dll"
        "${FFMPEG_ROOT}/bin/avutil-59.dll"
        "${FFMPEG_ROOT}/bin/swscale-8.dll"
        "${FFMPEG_ROOT}/bin/swresample-5.dll"
        "$<TARGET_FILE_DIR:appQSimplePlayer>"
)

target_compile_definitions(appQSimplePlayer
    PRIVATE
        APP_VERSION="${PROJECT_VERSION}"
        $<$<CONFIG:Debug>:QT_QML_DEBUG>
)

install(TARGETS appQSimplePlayer
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
