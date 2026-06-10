import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    property var playerController: null

    property string mediaTitle: ""
    property string mediaSubtitle: ""
    property string mediaSource: ""
    property bool playing: false
    property bool muted: false
    property real volume: 0.8
    property real playbackSpeed: 1.0
    property int positionMs: 0
    property int durationMs: 0
    property int selectedPlaylistIndex: -1

    signal openFileRequested()
    signal playRequested()
    signal pauseRequested()
    signal stopRequested()
    signal seekRequested(int positionMs)
    signal volumeRequested(real volume)
    signal muteRequested(bool muted)
    signal playlistActivated(int index)

    readonly property bool compactLayout: width < 920
    readonly property string stateLabel: {
        if (mediaSource === "") {
            return qsTr("等待打开")
        }
        if (playing) {
            return qsTr("播放中")
        }
        return qsTr("已暂停")
    }

    function syncFromController() {
        if (!playerController) {
            return
        }

        mediaTitle = playerController.mediaTitle || ""
        mediaSubtitle = playerController.mediaSubtitle || ""
        mediaSource = playerController.mediaSource ? playerController.mediaSource.toString() : ""
        playing = playerController.playing || false
        muted = playerController.muted || false
        volume = typeof playerController.volume === "number" ? playerController.volume : 0.8
        playbackSpeed = typeof playerController.playbackSpeed === "number" ? playerController.playbackSpeed : 1.0
        positionMs = typeof playerController.positionMs === "number" ? playerController.positionMs : 0
        durationMs = typeof playerController.durationMs === "number" ? playerController.durationMs : 0
    }

    onPlayerControllerChanged: syncFromController()

    Connections {
        target: root.playerController

        function onMediaTitleChanged() { root.syncFromController() }
        function onMediaSubtitleChanged() { root.syncFromController() }
        function onMediaSourceChanged() { root.syncFromController() }
        function onPlayingChanged() { root.syncFromController() }
        function onMutedChanged() { root.syncFromController() }
        function onVolumeChanged() { root.syncFromController() }
        function onPlaybackSpeedChanged() { root.syncFromController() }
        function onPositionMsChanged() { root.syncFromController() }
        function onDurationMsChanged() { root.syncFromController() }
    }

    ListModel {
        id: playlistModel

        ListElement {
            title: "Sample Clip 01"
            source: "/media/sample-01.mp4"
            durationMs: 198000
        }
        ListElement {
            title: "Sample Clip 02"
            source: "/media/sample-02.mp4"
            durationMs: 246000
        }
        ListElement {
            title: "Sample Clip 03"
            source: "/media/sample-03.mp4"
            durationMs: 133000
        }
        ListElement {
            title: "Sample Clip 04"
            source: "/media/sample-04.mp4"
            durationMs: 301000
        }
    }

    function callController(methodName, argument) {
        if (!playerController) {
            return false
        }

        const fn = playerController[methodName]
        if (typeof fn !== "function") {
            return false
        }

        if (typeof argument === "undefined") {
            fn.call(playerController)
        } else {
            fn.call(playerController, argument)
        }
        return true
    }

    function formatTime(milliseconds) {
        if (milliseconds <= 0 || isNaN(milliseconds)) {
            return "00:00"
        }

        const totalSeconds = Math.floor(milliseconds / 1000)
        const hours = Math.floor(totalSeconds / 3600)
        const minutes = Math.floor((totalSeconds % 3600) / 60)
        const seconds = totalSeconds % 60

        const paddedMinutes = hours > 0 ? String(minutes).padStart(2, "0") : String(minutes)
        const paddedSeconds = String(seconds).padStart(2, "0")

        if (hours > 0) {
            return `${hours}:${paddedMinutes}:${paddedSeconds}`
        }
        return `${paddedMinutes}:${paddedSeconds}`
    }

    function progressValue() {
        return durationMs > 0 ? Math.min(1, Math.max(0, positionMs / durationMs)) : 0
    }

    function togglePlayPause() {
        if (playing) {
            pauseRequested()
            callController("pause")
        } else {
            playRequested()
            callController("play")
        }
    }

    function stopPlayback() {
        stopRequested()
        callController("stop")
    }

    function applySeek(ms) {
        const clamped = Math.max(0, Math.min(durationMs || ms, ms))
        positionMs = clamped
        seekRequested(clamped)
        callController("seek", clamped)
    }

    function applyVolume(value) {
        const clamped = Math.max(0, Math.min(1, value))
        volumeRequested(clamped)
        callController("setVolume", clamped)
    }

    function activatePlaylistIndex(index) {
        selectedPlaylistIndex = index
        playlistActivated(index)

        const item = playlistModel.get(index)
        mediaTitle = item.title
        mediaSubtitle = item.source
        mediaSource = item.source
        durationMs = item.durationMs
        positionMs = 0
        playing = false

        if (playerController) {
            playerController.openFile(Qt.resolvedUrl(item.source))
            playerController.setPlaybackSpeed(playbackSpeed)
            playerController.setVolume(volume)
            playerController.setMuted(muted)
        }
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#08111d" }
            GradientStop { position: 0.55; color: "#101826" }
            GradientStop { position: 1.0; color: "#151b28" }
        }
    }

    Rectangle {
        x: -120
        y: -80
        width: 340
        height: 340
        radius: 170
        color: "#2b6cb0"
        opacity: 0.12
    }

    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: -80
        width: 280
        height: 280
        radius: 140
        color: "#38bdf8"
        opacity: 0.08
    }

    Loader {
        anchors.fill: parent
        anchors.margins: 20
        sourceComponent: root.compactLayout ? stackedLayout : desktopLayout
    }

    Component {
        id: desktopLayout

        Item {
            anchors.fill: parent

            ColumnLayout {
                anchors.fill: parent
                spacing: 14

                Pane {
                    Layout.fillWidth: true
                    padding: 16
                    background: Rectangle {
                        radius: 20
                        color: "#131b29"
                        border.color: "#2b3648"
                        border.width: 1
                    }

                    RowLayout {
                        anchors.fill: parent
                        spacing: 14

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            Text {
                                text: root.mediaTitle
                                color: "#f5f7fb"
                                font.pixelSize: 22
                                font.bold: true
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                text: root.mediaSubtitle
                                color: "#98a6be"
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }

                        Label {
                            text: root.stateLabel
                            color: "#dce8ff"
                            padding: 8
                            background: Rectangle {
                                radius: 999
                                color: root.playing ? "#0f766e" : "#334155"
                            }
                        }

                        Button {
                            text: qsTr("打开文件")
                            onClicked: {
                                root.openFileRequested()
                                root.callController("openFile")
                            }
                        }

                        Button {
                            text: root.playing ? qsTr("暂停") : qsTr("播放")
                            highlighted: true
                            onClicked: root.togglePlayPause()
                        }

                        Button {
                            text: qsTr("停止")
                            onClicked: root.stopPlayback()
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 14

                    Pane {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                        padding: 16
                        background: Rectangle {
                            radius: 24
                            color: "#0f1724"
                            border.color: "#263246"
                            border.width: 1
                        }

                        Item {
                            anchors.fill: parent

                            Rectangle {
                                anchors.fill: parent
                                radius: 18
                                color: "#05070b"
                                border.width: 1
                                border.color: "#243046"
                            }

                            Column {
                                anchors.centerIn: parent
                                spacing: 10

                                Rectangle {
                                    width: 88
                                    height: 88
                                    radius: 44
                                    color: "#0b1220"
                                    border.color: "#334155"
                                    border.width: 1

                                    Text {
                                        anchors.centerIn: parent
                                        text: "▶"
                                        color: root.playing ? "#38bdf8" : "#94a3b8"
                                        font.pixelSize: 30
                                        font.bold: true
                                    }
                                }

                                Text {
                                    text: root.mediaSource === "" ? qsTr("视频预览区") : qsTr("当前媒体已准备就绪")
                                    color: "#f5f7fb"
                                    font.pixelSize: 18
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                }

                                Text {
                                    text: root.mediaSource === "" ? qsTr("选择一个文件后，画面会在这里显示。") : root.mediaSource
                                    color: "#94a3b8"
                                    font.pixelSize: 12 
                                    wrapMode: Text.WordWrap
                                    horizontalAlignment: Text.AlignHCenter
                                    width: 360
                                }
                            }

                            Item {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.margins: 16
                                height: 70

                                RowLayout {
                                    anchors.fill: parent
                                    spacing: 12

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            Text {
                                                text: root.formatTime(root.positionMs)
                                                color: "#cbd5e1"
                                                font.pixelSize: 11
                                                width: 48
                                            }

                                            Slider {
                                                id: desktopProgressSlider
                                                Layout.fillWidth: true
                                                from: 0
                                                to: 1
                                                value: root.progressValue()
                                                onMoved: root.applySeek(Math.round(value * root.durationMs))
                                            }

                                            Text {
                                                text: root.formatTime(root.durationMs)
                                                color: "#cbd5e1"
                                                font.pixelSize: 11
                                                width: 48
                                                horizontalAlignment: Text.AlignRight
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 10

                                            Text {
                                                text: qsTr("播放速度")
                                                color: "#94a3b8"
                                                font.pixelSize: 11
                                            }

                                            Repeater {
                                                model: [0.75, 1.0, 1.25, 1.5]

                                                delegate: Button {
                                                    text: `${modelData.toFixed(2).replace(/\.00$/, "")}x`
                                                    checkable: true
                                                    checked: Math.abs(root.playbackSpeed - modelData) < 0.001
                                                    onClicked: root.playbackSpeed = modelData
                                                }
                                            }

                                            Item { Layout.fillWidth: true }

                                            CheckBox {
                                                Layout.minimumWidth: 96
                                                Layout.preferredWidth: 96
                                                padding: 0
                                                text: qsTr("静音")
                                                checked: root.muted
                                                indicator.width: 18
                                                indicator.height: 18
                                                contentItem: Text {
                                                    text: parent.text
                                                    color: "#e5eefc"
                                                    font.pixelSize: 12
                                                    verticalAlignment: Text.AlignVCenter
                                                    elide: Text.ElideRight
                                                    leftPadding: 6
                                                }
                                                onToggled: {
                                                    root.muted = checked
                                                    root.muteRequested(checked)
                                                    root.callController("setMuted", checked)
                                                }
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.preferredWidth: 190
                                        spacing: 6

                                        Text {
                                            text: qsTr("音量")
                                            color: "#94a3b8"
                                            font.pixelSize: 11
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 8

                                            Text {
                                                text: "0"
                                                color: "#94a3b8"
                                                font.pixelSize: 10
                                            }

                                            Slider {
                                                Layout.fillWidth: true
                                                from: 0
                                                to: 1
                                                value: root.volume
                                                onMoved: root.applyVolume(value)
                                            }

                                            Text {
                                                text: "100"
                                                color: "#94a3b8"
                                                font.pixelSize: 10
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Pane {
                        Layout.preferredWidth: 320
                        Layout.fillHeight: true
                        padding: 16
                        background: Rectangle {
                            radius: 24
                            color: "#111827"
                            border.color: "#263246"
                            border.width: 1
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true

                                Text {
                                    text: qsTr("播放列表")
                                    color: "#f5f7fb"
                                    font.pixelSize: 16
                                    font.bold: true
                                }

                                Item { Layout.fillWidth: true }

                                Label {
                                    text: `${playlistModel.count}`
                                    color: "#dbeafe"
                                    padding: 6
                                    background: Rectangle {
                                        radius: 999
                                        color: "#1d4ed8"
                                    }
                                }
                            }

                            ScrollView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true

                                ListView {
                                    id: playlistView
                                    width: parent.width
                                    height: parent.height
                                    spacing: 10
                                    model: playlistModel
                                    currentIndex: root.selectedPlaylistIndex

                                    delegate: ItemDelegate {
                                        width: playlistView.width
                                        text: title
                                        highlighted: index === playlistView.currentIndex
                                        onClicked: root.activatePlaylistIndex(index)

                                        contentItem: ColumnLayout {
                                            spacing: 2

                                            Text {
                                                text: title
                                                color: "#f8fafc"
                                                font.pixelSize: 13
                                                elide: Text.ElideRight
                                            }

                                            Text {
                                                text: source
                                                color: "#94a3b8"
                                                font.pixelSize: 11
                                                elide: Text.ElideRight
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: stackedLayout

        Item {
            anchors.fill: parent

            ColumnLayout {
                anchors.fill: parent
                spacing: 14

                Pane {
                    Layout.fillWidth: true
                    padding: 16
                    background: Rectangle {
                        radius: 20
                        color: "#131b29"
                        border.color: "#2b3648"
                        border.width: 1
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4

                                Text {
                                    text: root.mediaTitle
                                    color: "#f5f7fb"
                                    font.pixelSize: 20
                                    font.bold: true
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: root.mediaSubtitle
                                    color: "#98a6be"
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                            }

                            Label {
                                text: root.stateLabel
                                color: "#dce8ff"
                                padding: 8
                                background: Rectangle {
                                    radius: 999
                                    color: root.playing ? "#0f766e" : "#334155"
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Button {
                                text: qsTr("打开文件")
                                Layout.fillWidth: true
                                onClicked: {
                                    root.openFileRequested()
                                    root.callController("openFile")
                                }
                            }

                            Button {
                                text: root.playing ? qsTr("暂停") : qsTr("播放")
                                Layout.fillWidth: true
                                highlighted: true
                                onClicked: root.togglePlayPause()
                            }

                            Button {
                                text: qsTr("停止")
                                Layout.fillWidth: true
                                onClicked: root.stopPlayback()
                            }
                        }
                    }
                }

                Pane {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: 360
                    padding: 16
                    background: Rectangle {
                        radius: 24
                        color: "#0f1724"
                        border.color: "#263246"
                        border.width: 1
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 220
                            radius: 18
                            color: "#05070b"
                            border.width: 1
                            border.color: "#243046"

                            Column {
                                anchors.centerIn: parent
                                spacing: 8

                                Text {
                                    text: "▶"
                                    color: root.playing ? "#38bdf8" : "#94a3b8"
                                    font.pixelSize: 30
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    width: parent.width
                                }

                                Text {
                                    text: root.mediaSource === "" ? qsTr("视频预览区") : qsTr("当前媒体已准备就绪")
                                    color: "#f5f7fb"
                                    font.pixelSize: 17
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    width: parent.width
                                }

                                Text {
                                    text: root.mediaSource === "" ? qsTr("选择一个文件后，画面会在这里显示。") : root.mediaSource
                                    color: "#94a3b8"
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    horizontalAlignment: Text.AlignHCenter
                                    width: Math.min(parent.width - 32, 420)
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true

                                Text {
                                    text: root.formatTime(root.positionMs)
                                    color: "#cbd5e1"
                                    font.pixelSize: 11
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    text: root.formatTime(root.durationMs)
                                    color: "#cbd5e1"
                                    font.pixelSize: 11
                                }
                            }

                            Slider {
                                Layout.fillWidth: true
                                from: 0
                                to: 1
                                value: root.progressValue()
                                onMoved: root.applySeek(Math.round(value * root.durationMs))
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    text: qsTr("音量")
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                }

                                Slider {
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 1
                                    value: root.volume
                                    onMoved: root.applyVolume(value)
                                }

                                CheckBox {
                                    Layout.minimumWidth: 96
                                    Layout.preferredWidth: 96
                                    padding: 0
                                    text: qsTr("静音")
                                    checked: root.muted
                                    indicator.width: 18
                                    indicator.height: 18
                                    contentItem: Text {
                                        text: parent.text
                                        color: "#e5eefc"
                                        font.pixelSize: 12
                                        verticalAlignment: Text.AlignVCenter
                                        elide: Text.ElideRight
                                        leftPadding: 6
                                    }
                                    onToggled: {
                                        root.muted = checked
                                        root.muteRequested(checked)
                                        root.callController("setMuted", checked)
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    text: qsTr("速度")
                                    color: "#94a3b8"
                                    font.pixelSize: 11
                                }

                                Repeater {
                                    model: [0.75, 1.0, 1.25, 1.5]

                                    delegate: Button {
                                        text: `${modelData.toFixed(2).replace(/\.00$/, "")}x`
                                        checkable: true
                                        checked: Math.abs(root.playbackSpeed - modelData) < 0.001
                                        onClicked: root.playbackSpeed = modelData
                                    }
                                }
                            }
                        }
                    }
                }

                Pane {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredHeight: 240
                    padding: 16
                    background: Rectangle {
                        radius: 24
                        color: "#111827"
                        border.color: "#263246"
                        border.width: 1
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                text: qsTr("播放鍒楄〃")
                                color: "#f5f7fb"
                                font.pixelSize: 16
                                font.bold: true
                            }

                            Item { Layout.fillWidth: true }

                            Label {
                                text: `${playlistModel.count}`
                                color: "#dbeafe"
                                padding: 6
                                background: Rectangle {
                                    radius: 999
                                    color: "#1d4ed8"
                                }
                            }
                        }

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true

                            ListView {
                                id: compactPlaylistView
                                width: parent.width
                                height: parent.height
                                spacing: 10
                                model: playlistModel
                                currentIndex: root.selectedPlaylistIndex

                                delegate: ItemDelegate {
                                    width: compactPlaylistView.width
                                    highlighted: index === compactPlaylistView.currentIndex
                                    onClicked: root.activatePlaylistIndex(index)

                                    contentItem: ColumnLayout {
                                        spacing: 2

                                        Text {
                                            text: title
                                            color: "#f8fafc"
                                            font.pixelSize: 13
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            text: source
                                            color: "#94a3b8"
                                            font.pixelSize: 11
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
