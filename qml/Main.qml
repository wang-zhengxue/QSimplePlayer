import QtQuick
import QtQuick.Controls
import QSimplePlayer

ApplicationWindow {
    id: mainWindow
    readonly property var appPlayerController: playerController

    visible: true
    width: 960
    height: 600
    title: "QSimplePlayer"

    PlayerPage {
        anchors.fill: parent
        playerController: mainWindow.appPlayerController
    }
}
