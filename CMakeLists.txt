cmake_minimum_required(VERSION 3.16)

project(QSimplePlayer VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(QT_QML_GENERATE_QMLLS_INI ON)

find_package(Qt6 REQUIRED COMPONENTS Quick)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(appQSimplePlayer
    main.cpp
    src/player/playercontroller.h src/player/playercontroller.cpp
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

target_link_libraries(appQSimplePlayer
    PRIVATE Qt6::Quick
)

install(TARGETS appQSimplePlayer
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
