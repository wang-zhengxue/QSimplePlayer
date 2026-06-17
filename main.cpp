#include <QDebug>
#include <QMetaType>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

#include "src/player/playercontroller.h"
#include "src/player/playerstate.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    qRegisterMetaType<PlayerTypes::PlayerState>("PlayerTypes::PlayerState");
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
