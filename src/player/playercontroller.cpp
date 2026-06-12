#include "playercontroller.h"

#include <QFileInfo>

#include <algorithm>

namespace
{
constexpr float kMinVolume = 0.0f;
constexpr float kMaxVolume = 1.0f;
constexpr float kMinPlaybackSpeed = 0.25f;
constexpr float kMaxPlaybackSpeed = 4.0f;
}

PlayerController::PlayerController(QObject *parent)
    : QObject(parent)
{
}

QString PlayerController::mediaTitle() const
{
    return m_mediaTitle;
}

QString PlayerController::mediaSubtitle() const
{
    return m_mediaSubtitle;
}

QUrl PlayerController::mediaSource() const
{
    return m_mediaSource;
}

QString PlayerController::mediaSourceDisplay() const
{
    if (m_mediaSource.isLocalFile()) {
        return m_mediaSource.toLocalFile();
    }

    return m_mediaSource.toString();
}

bool PlayerController::playing() const
{
    return m_playing;
}

bool PlayerController::muted() const
{
    return m_muted;
}

float PlayerController::volume() const
{
    return m_volume;
}

float PlayerController::playbackSpeed() const
{
    return m_playbackSpeed;
}

qint64 PlayerController::positionMs() const
{
    return m_positionMs;
}

qint64 PlayerController::durationMs() const
{
    return m_durationMs;
}

void PlayerController::openFile()
{
    qDebug() << "[PlayerController::openFile]";
    emit fileOpenRequested();
}

void PlayerController::openFileUrl(const QUrl &url)
{
    if (!url.isValid() || url.isEmpty()) {
        return;
    }

    const QFileInfo fileInfo(url.toLocalFile());
    const QString fileName = fileInfo.fileName().isEmpty() ? url.toString() : fileInfo.fileName();

    setMediaSource(url);
    setMediaTitle(fileName);
    setMediaSubtitle(url.toString(QUrl::PreferLocalFile));
    setDurationMs(0);
    setPositionMs(0);
    setPlaying(false);
}

void PlayerController::play()
{
    if (m_mediaSource.isEmpty()) {
        return;
    }

    setPlaying(true);
}

void PlayerController::pause()
{
    setPlaying(false);
}

void PlayerController::stop()
{
    setPlaying(false);
    setPositionMs(0);
}

void PlayerController::seek(qint64 positionMs)
{
    if (positionMs < 0) {
        positionMs = 0;
    }

    if (m_durationMs > 0) {
        positionMs = std::min(positionMs, m_durationMs);
    }

    setPositionMs(positionMs);
}

void PlayerController::setVolume(float volume)
{
    const float clampedVolume = std::clamp(volume, kMinVolume, kMaxVolume);
    if (qFuzzyCompare(m_volume, clampedVolume)) {
        return;
    }

    m_volume = clampedVolume;
    emit volumeChanged();
}

void PlayerController::setMuted(bool muted)
{
    if (m_muted == muted) {
        return;
    }

    m_muted = muted;
    emit mutedChanged();
}

void PlayerController::setPlaybackSpeed(float playbackSpeed)
{
    const float clampedSpeed = std::clamp(playbackSpeed, kMinPlaybackSpeed, kMaxPlaybackSpeed);
    if (qFuzzyCompare(m_playbackSpeed, clampedSpeed)) {
        return;
    }

    m_playbackSpeed = clampedSpeed;
    emit playbackSpeedChanged();
}

void PlayerController::setMediaTitle(const QString &mediaTitle)
{
    if (m_mediaTitle == mediaTitle) {
        return;
    }

    m_mediaTitle = mediaTitle;
    emit mediaTitleChanged();
}

void PlayerController::setMediaSubtitle(const QString &mediaSubtitle)
{
    if (m_mediaSubtitle == mediaSubtitle) {
        return;
    }

    m_mediaSubtitle = mediaSubtitle;
    emit mediaSubtitleChanged();
}

void PlayerController::setMediaSource(const QUrl &mediaSource)
{
    if (m_mediaSource == mediaSource) {
        return;
    }

    m_mediaSource = mediaSource;
    emit mediaSourceChanged();
}

void PlayerController::setPlaying(bool playing)
{
    if (m_playing == playing) {
        return;
    }

    m_playing = playing;
    emit playingChanged();
}

void PlayerController::setPositionMs(qint64 positionMs)
{
    if (m_positionMs == positionMs) {
        return;
    }

    m_positionMs = positionMs;
    emit positionMsChanged();
}

void PlayerController::setDurationMs(qint64 durationMs)
{
    if (m_durationMs == durationMs) {
        return;
    }

    m_durationMs = durationMs;
    emit durationMsChanged();
}
