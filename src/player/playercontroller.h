#pragma once

#include <QObject>
#include <QUrl>

#include "playerstate.h"

class PlayerCore;
class PlaylistModel;
class VideoFrameProvider;

// 给 QML 暴露的门面对象，统一转发播放控制、状态和播放列表数据。
class PlayerController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *playlistModel READ playlistModel CONSTANT)
    Q_PROPERTY(QString mediaTitle READ mediaTitle NOTIFY mediaTitleChanged)
    Q_PROPERTY(QString mediaSubtitle READ mediaSubtitle NOTIFY mediaSubtitleChanged)
    Q_PROPERTY(QUrl mediaSource READ mediaSource NOTIFY mediaSourceChanged)
    Q_PROPERTY(QString mediaSourceDisplay READ mediaSourceDisplay NOTIFY mediaSourceChanged)
    Q_PROPERTY(QString stateLabel READ stateLabel NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY mutedChanged)
    Q_PROPERTY(float volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(float playbackSpeed READ playbackSpeed WRITE setPlaybackSpeed NOTIFY playbackSpeedChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionMsChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY durationMsChanged)
    Q_PROPERTY(qint64 videoFrameToken READ videoFrameToken NOTIFY videoFrameTokenChanged)
    Q_PROPERTY(PlayerTypes::PlayerState state READ state NOTIFY stateChanged)

public:
    explicit PlayerController(QObject *parent = nullptr);
    ~PlayerController() override;

    QObject *playlistModel() const;
    QString mediaTitle() const;
    QString mediaSubtitle() const;
    QUrl mediaSource() const;
    QString mediaSourceDisplay() const;
    QString stateLabel() const;
    QString statusText() const;
    bool playing() const;
    bool muted() const;
    float volume() const;
    float playbackSpeed() const;
    qint64 positionMs() const;
    qint64 durationMs() const;
    qint64 videoFrameToken() const;
    PlayerTypes::PlayerState state() const;

    void setVideoFrameProvider(VideoFrameProvider *videoFrameProvider);
    Q_INVOKABLE void openFileUrl(const QUrl &url);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(qint64 positionMs);
    Q_INVOKABLE void setVolume(float volume);
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE void setPlaybackSpeed(float playbackSpeed);
    Q_INVOKABLE int appendPlaylistUrl(const QUrl &url, qint64 durationMs = 0);
    Q_INVOKABLE void activatePlaylistIndex(int index);
    Q_INVOKABLE void activateRelativePlaylist(int offset);
    Q_INVOKABLE bool removePlaylistIndex(int index);
    Q_INVOKABLE void clearPlaylist();

signals:
    void mediaTitleChanged();
    void mediaSubtitleChanged();
    void mediaSourceChanged();
    void playingChanged();
    void mutedChanged();
    void volumeChanged();
    void playbackSpeedChanged();
    void positionMsChanged();
    void durationMsChanged();
    void videoFrameTokenChanged();
    void stateChanged();
    void statusTextChanged();
    void playlistCurrentIndexChanged();

private:
    PlayerCore *m_playerCore = nullptr;
    PlaylistModel *m_playlistModel = nullptr;
};
