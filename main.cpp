#include <QDebug>
#include <QMetaType>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

#include "src/player/playercontroller.h"
#include "src/player/playerstate.h"
#include "src/platform/videoframeprovider.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    // PlayerState 会跨越 C++/QML 边界和 queued connection 传递，先注册元类型更稳妥。
    qRegisterMetaType<PlayerTypes::PlayerState>("PlayerTypes::PlayerState");
    PlayerController playerController;
    auto *videoFrameProvider = new VideoFrameProvider;
    playerController.setVideoFrameProvider(videoFrameProvider);

    QQmlApplicationEngine engine;
    // QML 通过上下文属性访问控制器，通过 image provider 获取最新解码帧。
    engine.rootContext()->setContextProperty("playerController", &playerController);
    engine.addImageProvider(QStringLiteral("videoFrame"), videoFrameProvider);
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.loadFromModule("QSimplePlayer", "Main");

    return QCoreApplication::exec();
}
