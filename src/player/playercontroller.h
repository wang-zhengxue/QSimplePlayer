#pragma once

#include <QObject>
#include <QUrl>

class PlayerController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString mediaTitle READ mediaTitle NOTIFY mediaTitleChanged)
    Q_PROPERTY(QString mediaSubtitle READ mediaSubtitle NOTIFY mediaSubtitleChanged)
    Q_PROPERTY(QUrl mediaSource READ mediaSource NOTIFY mediaSourceChanged)
    Q_PROPERTY(QString mediaSourceDisplay READ mediaSourceDisplay NOTIFY mediaSourceChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY mutedChanged)
    Q_PROPERTY(float volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(float playbackSpeed READ playbackSpeed WRITE setPlaybackSpeed NOTIFY playbackSpeedChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY positionMsChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY durationMsChanged)

public:
    explicit PlayerController(QObject *parent = nullptr);

    QString mediaTitle() const;
    QString mediaSubtitle() const;
    QUrl mediaSource() const;
    QString mediaSourceDisplay() const;
    bool playing() const;
    bool muted() const;
    float volume() const;
    float playbackSpeed() const;
    qint64 positionMs() const;
    qint64 durationMs() const;

    Q_INVOKABLE void openFile();
    Q_INVOKABLE void openFileUrl(const QUrl &url);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(qint64 positionMs);
    Q_INVOKABLE void setVolume(float volume);
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE void setPlaybackSpeed(float playbackSpeed);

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
    void fileOpenRequested();

private:
    void setMediaTitle(const QString &mediaTitle);
    void setMediaSubtitle(const QString &mediaSubtitle);
    void setMediaSource(const QUrl &mediaSource);
    void setPlaying(bool playing);
    void setPositionMs(qint64 positionMs);
    void setDurationMs(qint64 durationMs);

    QString m_mediaTitle;
    QString m_mediaSubtitle;
    QUrl m_mediaSource;
    bool m_playing = false;
    bool m_muted = false;
    float m_volume = 0.8f;
    float m_playbackSpeed = 1.0f;
    qint64 m_positionMs = 0;
    qint64 m_durationMs = 0;
};
