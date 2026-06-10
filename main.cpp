#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

#include "src/player/playercontroller.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    PlayerController playerController;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("playerController", &playerController);
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.loadFromModule("QSimplePlayer", "Main");

    return QCoreApplication::exec();
}
