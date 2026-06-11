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

    readonly property bool compactLayout: width < 820
    readonly property color mainColor: "#09102B"
    readonly property color secondaryColor: "#FFFFFF"
    readonly property color dimColor: "#AAB4C8"
    readonly property color highlightColor: "#41CD52"
    readonly property string iconBase: "../assets/media-controls/"
    readonly property string displayTitle: mediaTitle === "" ? qsTr("QSimplePlayer") : mediaTitle
    readonly property string displaySubtitle: mediaSubtitle === "" ? qsTr("打开媒体文件开始播放") : mediaSubtitle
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
            return "00:00:00"
        }

        const totalSeconds = Math.floor(milliseconds / 1000)
        const hours = Math.floor(totalSeconds / 3600)
        const minutes = Math.floor((totalSeconds % 3600) / 60)
        const seconds = totalSeconds % 60
        return `${String(hours).padStart(2, "0")}:${String(minutes).padStart(2, "0")}:${String(seconds).padStart(2, "0")}`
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
        volume = clamped
        volumeRequested(clamped)
        callController("setVolume", clamped)
    }

    function applyMuted(value) {
        muted = value
        muteRequested(value)
        callController("setMuted", value)
    }

    function applyPlaybackSpeed(value) {
        const clamped = Math.max(0.5, Math.min(2.5, value))
        playbackSpeed = clamped
        callController("setPlaybackSpeed", clamped)
    }

    function activatePlaylistIndex(index) {
        if (index < 0 || index >= playlistModel.count) {
            return
        }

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
            playerController.openFileUrl(Qt.resolvedUrl(item.source))
            playerController.setPlaybackSpeed(playbackSpeed)
            playerController.setVolume(volume)
            playerController.setMuted(muted)
        }
    }

    function activateRelativePlaylist(offset) {
        const nextIndex = selectedPlaylistIndex < 0 ? 0 : (selectedPlaylistIndex + offset + playlistModel.count) % playlistModel.count
        activatePlaylistIndex(nextIndex)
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

        ListElement { title: "Sample Clip 01"; source: "/media/sample-01.mp4"; durationMs: 198000 }
        ListElement { title: "Sample Clip 02"; source: "/media/sample-02.mp4"; durationMs: 246000 }
        ListElement { title: "Sample Clip 03"; source: "/media/sample-03.mp4"; durationMs: 133000 }
        ListElement { title: "Sample Clip 04"; source: "/media/sample-04.mp4"; durationMs: 301000 }
    }

    component ControlButton: Button {
        id: control

        property alias source: icon.source
        property bool active: false
        property bool emphasized: false

        implicitWidth: 44
        implicitHeight: 44
        flat: true
        padding: 9

        contentItem: Image {
            id: icon
            fillMode: Image.PreserveAspectFit
            opacity: control.enabled ? 1.0 : 0.35
        }

        background: Rectangle {
            radius: width / 2
            color: control.down ? Qt.rgba(0.255, 0.804, 0.322, 0.32)
                                : control.hovered ? (control.emphasized ? Qt.rgba(0.255, 0.804, 0.322, 0.28) : Qt.rgba(1, 1, 1, 0.16))
                                : control.emphasized ? Qt.rgba(1, 1, 1, 0.12)
                                : control.active ? Qt.rgba(1, 1, 1, 0.09) : "transparent"
            border.width: control.emphasized || control.active ? 1 : 0
            border.color: control.hovered || control.down ? root.highlightColor : Qt.rgba(1, 1, 1, 0.25)
        }
    }

    component MediaSlider: Slider {
        id: slider

        property color railColor: root.highlightColor
        property real railOpacity: 0.2

        implicitHeight: 28

        background: Rectangle {
            x: slider.leftPadding
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            width: slider.availableWidth
            height: 8
            radius: 10
            color: slider.railColor
            opacity: slider.railOpacity
            border.color: slider.railColor
            border.width: 1
        }

        Rectangle {
            x: slider.leftPadding
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            width: slider.visualPosition * slider.availableWidth
            height: 8
            radius: 10
            color: slider.railColor
        }

        handle: Rectangle {
            x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            implicitWidth: 10
            implicitHeight: 10
            radius: 5
            color: slider.pressed ? root.secondaryColor : "transparent"
            border.width: slider.hovered || slider.pressed ? 1 : 0
            border.color: root.secondaryColor
        }
    }

    Rectangle {
        anchors.fill: parent
        color: root.mainColor
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.compactLayout ? 12 : 18
        spacing: root.compactLayout ? 10 : 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            ControlButton {
                source: root.iconBase + "Add_file.svg"
                emphasized: true
                onClicked: {
                    root.openFileRequested()
                    root.callController("openFile")
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    Layout.fillWidth: true
                    text: root.displayTitle
                    color: root.secondaryColor
                    font.pixelSize: root.compactLayout ? 18 : 22
                    font.bold: true
                    elide: Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    text: root.displaySubtitle
                    color: root.dimColor
                    font.pixelSize: 12
                    elide: Text.ElideMiddle
                }
            }

            Label {
                text: root.stateLabel
                visible: !root.compactLayout
                color: root.highlightColor
                font.bold: true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: root.compactLayout ? 0 : 14

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1

                Rectangle {
                    anchors.fill: parent
                    color: "#050817"
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.08)
                }

                Column {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 48, 560)
                    spacing: 14

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 86
                        height: 86
                        radius: 43
                        color: Qt.rgba(0.255, 0.804, 0.322, root.playing ? 0.16 : 0.08)
                        border.color: root.highlightColor
                        border.width: 1

                        Image {
                            anchors.centerIn: parent
                            width: 34
                            height: 34
                            source: root.playing ? root.iconBase + "Stop_Icon.svg" : root.iconBase + "Play_Icon.svg"
                            fillMode: Image.PreserveAspectFit
                        }
                    }

                    Label {
                        width: parent.width
                        text: root.mediaSource === "" ? qsTr("视频预览区") : root.mediaSource
                        color: root.secondaryColor
                        font.pixelSize: 16
                        font.bold: root.mediaSource === ""
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideMiddle
                    }

                    Label {
                        width: parent.width
                        text: root.mediaSource === "" ? qsTr("界面控制风格已迁移为 Qt 官方多媒体播放器示例样式") : root.stateLabel
                        color: root.dimColor
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Pane {
                visible: !root.compactLayout
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                padding: 0
                background: Rectangle {
                    color: Qt.rgba(1, 1, 1, 0.035)
                    border.color: Qt.rgba(1, 1, 1, 0.08)
                    border.width: 1
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true

                        Image {
                            source: root.iconBase + "Playlist_Icon.svg"
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24
                        }

                        Label {
                            text: qsTr("播放列表")
                            color: root.secondaryColor
                            font.pixelSize: 16
                            font.bold: true
                        }

                        Item { Layout.fillWidth: true }

                        Label {
                            text: playlistModel.count
                            color: root.highlightColor
                            font.bold: true
                        }
                    }

                    ListView {
                        id: playlistView
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 4
                        model: playlistModel
                        currentIndex: root.selectedPlaylistIndex

                        delegate: ItemDelegate {
                            width: playlistView.width
                            height: 56
                            highlighted: index === playlistView.currentIndex
                            onClicked: root.activatePlaylistIndex(index)

                            background: Rectangle {
                                color: highlighted ? Qt.rgba(0.255, 0.804, 0.322, 0.13)
                                                   : hovered ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                                border.width: highlighted ? 1 : 0
                                border.color: root.highlightColor
                            }

                            contentItem: ColumnLayout {
                                spacing: 2

                                Label {
                                    Layout.fillWidth: true
                                    text: title
                                    color: root.secondaryColor
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: source
                                    color: root.dimColor
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                }
                            }
                        }
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 4
                Layout.rightMargin: 4
                spacing: 10

                Label {
                    text: root.formatTime(root.positionMs)
                    color: root.secondaryColor
                    font.bold: true
                    font.pixelSize: 12
                    Layout.preferredWidth: 64
                }

                MediaSlider {
                    Layout.fillWidth: true
                    enabled: root.durationMs > 0
                    to: 1.0
                    value: root.progressValue()
                    railColor: root.highlightColor
                    railOpacity: root.mediaSource === "" ? 0.10 : 0.22
                    onMoved: root.applySeek(Math.round(value * root.durationMs))
                }

                Label {
                    text: root.formatTime(root.durationMs)
                    color: root.secondaryColor
                    font.bold: true
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignRight
                    Layout.preferredWidth: 64
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: root.compactLayout ? 116 : 70
                spacing: 10

                RowLayout {
                    Layout.fillWidth: !root.compactLayout
                    Layout.maximumWidth: root.compactLayout ? 16777215 : 210
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 8

                    Image {
                        visible: !root.compactLayout
                        source: root.iconBase + "Rate_Icon.svg"
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22
                    }

                    MediaSlider {
                        Layout.fillWidth: true
                        Layout.minimumWidth: root.compactLayout ? 80 : 110
                        from: 0.5
                        to: 2.5
                        stepSize: 0.5
                        snapMode: Slider.SnapOnRelease
                        value: root.playbackSpeed
                        onMoved: root.applyPlaybackSpeed(value)
                    }

                    Label {
                        text: root.playbackSpeed.toFixed(1) + "x"
                        color: root.highlightColor
                        font.bold: true
                        Layout.preferredWidth: 36
                    }
                }

                Item { Layout.fillWidth: true }

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: root.compactLayout ? 8 : 18

                    ControlButton {
                        source: root.iconBase + "Previous_Icon.svg"
                        emphasized: true
                        onClicked: root.activateRelativePlaylist(-1)
                    }

                    ControlButton {
                        implicitWidth: 54
                        implicitHeight: 54
                        source: root.playing ? root.iconBase + "Stop_Icon.svg" : root.iconBase + "Play_Icon.svg"
                        active: true
                        onClicked: root.togglePlayPause()
                    }

                    ControlButton {
                        source: root.iconBase + "Stop_Icon.svg"
                        onClicked: root.stopPlayback()
                    }

                    ControlButton {
                        source: root.iconBase + "Next_Icon.svg"
                        emphasized: true
                        onClicked: root.activateRelativePlaylist(1)
                    }
                }

                Item { Layout.fillWidth: true }

                RowLayout {
                    Layout.fillWidth: !root.compactLayout
                    Layout.maximumWidth: root.compactLayout ? 16777215 : 230
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 8

                    ControlButton {
                        implicitWidth: 36
                        implicitHeight: 36
                        source: root.iconBase + "Mute_Icon.svg"
                        active: root.muted
                        emphasized: true
                        onClicked: root.applyMuted(!root.muted)
                    }

                    MediaSlider {
                        Layout.fillWidth: true
                        Layout.minimumWidth: root.compactLayout ? 80 : 120
                        enabled: !root.muted
                        from: 0
                        to: 1
                        value: root.volume
                        onMoved: root.applyVolume(value)
                    }

                    Image {
                        source: root.iconBase + "Volume_Icon.svg"
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22
                    }
                }
            }

            Pane {
                visible: root.compactLayout
                Layout.fillWidth: true
                Layout.preferredHeight: 176
                padding: 0
                background: Rectangle {
                    color: Qt.rgba(1, 1, 1, 0.035)
                    border.color: Qt.rgba(1, 1, 1, 0.08)
                    border.width: 1
                }

                ListView {
                    id: compactPlaylistView
                    anchors.fill: parent
                    anchors.margins: 10
                    clip: true
                    spacing: 4
                    model: playlistModel
                    currentIndex: root.selectedPlaylistIndex

                    delegate: ItemDelegate {
                        width: compactPlaylistView.width
                        height: 48
                        highlighted: index === compactPlaylistView.currentIndex
                        onClicked: root.activatePlaylistIndex(index)

                        background: Rectangle {
                            color: highlighted ? Qt.rgba(0.255, 0.804, 0.322, 0.13)
                                               : hovered ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                            border.width: highlighted ? 1 : 0
                            border.color: root.highlightColor
                        }

                        contentItem: Label {
                            text: `${title}  ${root.formatTime(durationMs)}`
                            color: root.secondaryColor
                            elide: Text.ElideRight
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
        }
    }
}
