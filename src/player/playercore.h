#pragma once

#include <QObject>
#include <QUrl>

#include "playerstate.h"

class QThread;
class VideoFrameProvider;
class DemuxWorker;
class DecodeWorker;
class OutputWorker;
struct PlaybackSession;

// 播放核心负责媒体会话、FFmpeg 资源、后台解码线程以及对 QML 暴露的状态字段。
class PlayerCore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString mediaTitle READ mediaTitle NOTIFY mediaTitleChanged)
    Q_PROPERTY(QString mediaSubtitle READ mediaSubtitle NOTIFY mediaSubtitleChanged)
    Q_PROPERTY(QUrl mediaSource READ mediaSource NOTIFY mediaSourceChanged)
    Q_PROPERTY(QString mediaSourceDisplay READ mediaSourceDisplay NOTIFY mediaSourceChanged)
    Q_PROPERTY(QString stateLabel READ stateLabel NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY mutedChanged)
    Q_PROPERTY(float volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(float playbackSpeed READ playbackSpeed NOTIFY playbackSpeedChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionMsChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY durationMsChanged)
    Q_PROPERTY(qint64 videoFrameToken READ videoFrameToken NOTIFY videoFrameTokenChanged)
    Q_PROPERTY(PlayerTypes::PlayerState state READ state NOTIFY stateChanged)

public:
    explicit PlayerCore(QObject *parent = nullptr);
    ~PlayerCore() override;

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
    void openFileUrl(const QUrl &url);
    void clearMedia();
    void play();
    void pause();
    void stop();
    void seek(qint64 positionMs);
    void setVolume(float volume);
    void setMuted(bool muted);
    void setPlaybackSpeed(float playbackSpeed);
    void notifyVideoFrameUpdated();
    void updatePlaybackPosition(qint64 positionMs);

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

private:
    bool prepareSession(const QUrl &url, QString *errorMessage = nullptr);
    void closeSession();
    void stopPlaybackThread();
    void startPlaybackThread();
    void seekSession(qint64 positionMs);

    void setMediaTitle(const QString &mediaTitle);
    void setMediaSubtitle(const QString &mediaSubtitle);
    void setMediaSource(const QUrl &mediaSource);
    void setPlaying(bool playing);
    void setPositionMs(qint64 positionMs);
    void setDurationMs(qint64 durationMs);
    void setVideoFrameToken(qint64 videoFrameToken);
    void setState(PlayerTypes::PlayerState state);
    void setStatusText(const QString &statusText);

    QString m_mediaTitle;
    QString m_mediaSubtitle;
    QUrl m_mediaSource;
    QString m_statusText;
    bool m_playing = false;
    bool m_muted = false;
    float m_volume = 0.8f;
    float m_playbackSpeed = 1.0f;
    qint64 m_positionMs = 0;
    qint64 m_durationMs = 0;
    qint64 m_videoFrameToken = 0;
    PlayerTypes::PlayerState m_state = PlayerTypes::PlayerState::Idle;
    VideoFrameProvider *m_videoFrameProvider = nullptr;
    PlaybackSession *m_session = nullptr;
    QThread *m_demuxThread = nullptr;
    QThread *m_audioDecodeThread = nullptr;
    QThread *m_videoDecodeThread = nullptr;
    QThread *m_audioOutputThread = nullptr;
    QThread *m_videoOutputThread = nullptr;
    DemuxWorker *m_demuxWorker = nullptr;
    DecodeWorker *m_audioDecodeWorker = nullptr;
    DecodeWorker *m_videoDecodeWorker = nullptr;
    OutputWorker *m_audioOutputWorker = nullptr;
    OutputWorker *m_videoOutputWorker = nullptr;
    int m_runningPlaybackWorkers = 0;
    int m_expectedPlaybackWorkers = 0;
    int m_workersReachedEnd = 0;
    quint64 m_playbackRunId = 0;
    bool m_demuxReachedEnd = false;
};
