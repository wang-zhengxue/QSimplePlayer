import QtQuick
import QtQuick.Controls
import QSimplePlayer

ApplicationWindow {
    visible: true
    width: 960
    height: 600
    title: "QSimplePlayer"

    PlayerPage {
        anchors.fill: parent
        playerController: playerController
    }
}
