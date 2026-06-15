cmake_minimum_required(VERSION 3.22)

project(QSimplePlayer VERSION 0.1.1 LANGUAGES CXX)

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

find_package(Qt6 REQUIRED COMPONENTS Quick Widgets)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(appQSimplePlayer
    main.cpp
    src/player/playerstate.h
    src/player/playercore.h src/player/playercore.cpp
    src/player/playercontroller.h src/player/playercontroller.cpp
    src/playlist/playlistitem.h
    src/playlist/playlistmodel.h src/playlist/playlistmodel.cpp
)

qt_add_qml_module(appQSimplePlayer
    URI QSimplePlayer
    QML_FILES
        qml/Main.qml
        qml/pages/PlayerPage.qml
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
target_include_directories(appQSimplePlayer PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/src/common)

target_link_libraries(appQSimplePlayer
    PRIVATE Qt6::Quick Qt6::Widgets
)

install(TARGETS appQSimplePlayer
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
