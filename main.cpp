#include <QApplication>
#include <QDebug>
#include <QFileDialog>
#include <QMetaType>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QStandardPaths>

#include "src/player/playercontroller.h"
#include "src/player/playerstate.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    qRegisterMetaType<PlayerTypes::PlayerState>("PlayerTypes::PlayerState");
    PlayerController playerController;

    QObject::connect(&playerController, &PlayerController::fileOpenRequested, &app, [&playerController]() {
        qDebug() << "[QSimplePlayer] open file requested from UI";

        const QString initialDirectory =
            QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
        const QString selectedFile = QFileDialog::getOpenFileName(
            nullptr,
            QStringLiteral("Open Media File"),
            initialDirectory,
            QStringLiteral("Media Files (*.mp4 *.mkv *.avi *.mov *.mp3 *.wav *.flac);;All Files (*.*)"));

        if (selectedFile.isEmpty()) {
            qDebug() << "[QSimplePlayer] open file canceled";
            return;
        }

        const QUrl selectedUrl = QUrl::fromLocalFile(selectedFile);
        qDebug() << "[QSimplePlayer] selected media file:" << selectedUrl.toString();
        const int playlistIndex = playerController.appendPlaylistUrl(selectedUrl);
        if (playlistIndex >= 0) {
            playerController.activatePlaylistIndex(playlistIndex);
            return;
        }

        playerController.openFileUrl(selectedUrl);
    });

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
