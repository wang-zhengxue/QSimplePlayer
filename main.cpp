#include <QDebug>
#include <QMetaType>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <qqml.h>

#include "src/player/playercontroller.h"
#include "src/player/playerstate.h"
#include "src/platform/videoframeitem.h"
#include "src/platform/videoframeprovider.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    // PlayerState 会跨越 C++/QML 边界和 queued connection 传递，先注册元类型更稳妥。
    qRegisterMetaType<PlayerTypes::PlayerState>("PlayerTypes::PlayerState");
    // 先显式注册自定义视频渲染项，避免仅依赖自动 QML 注册时出现类型不可见。
    // qmlRegisterType<VideoFrameItem>("QSimplePlayer", 1, 0, "VideoFrameItem");

    PlayerController playerController;
    auto *videoFrameProvider = new VideoFrameProvider;
    playerController.setVideoFrameProvider(videoFrameProvider);

    QQmlApplicationEngine engine;
    // QML 通过上下文属性访问控制器和共享视频帧缓存。
    // 旧的 image provider 注册保留为过渡能力，新的视频渲染项直接消费 VideoFrameProvider。
    engine.rootContext()->setContextProperty("playerController", &playerController);
    engine.rootContext()->setContextProperty("videoFrameProvider", videoFrameProvider);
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
