import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtCore
import QSimplePlayer

ApplicationWindow {
    id: mainWindow
    readonly property var appPlayerController: playerController

    visible: true
    width: 960
    height: 600
    title: "QSimplePlayer"

    FileDialog {
        id: openFileDialog
        title: qsTr("Open Media File")
        currentFolder: StandardPaths.writableLocation(StandardPaths.MoviesLocation)
        fileMode: FileDialog.OpenFile
        nameFilters: [
            qsTr("Media Files (*.mp4 *.mkv *.avi *.mov *.mp3 *.wav *.flac)"),
            qsTr("All Files (*.*)")
        ]

        onAccepted: {
            if (!mainWindow.appPlayerController) {
                return
            }

            mainWindow.appPlayerController.openFileUrl(selectedFile)
        }
    }

    PlayerPage {
        anchors.fill: parent
        playerController: mainWindow.appPlayerController
        onOpenFileRequested: openFileDialog.open()
    }
}
