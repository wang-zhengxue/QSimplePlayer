#include "playercontroller.h"

#include "playercore.h"
#include "../playlist/playlistmodel.h"
#include "../platform/videoframeprovider.h"

PlayerController::PlayerController(QObject *parent)
    : QObject(parent)
    , m_playerCore(new PlayerCore(this))
    , m_playlistModel(new PlaylistModel(this))
{
    // 这里把 PlayerCore 的状态信号原样转发给控制器。
    // QML 只绑定 PlayerController，即可收到来自底层播放核心的全部状态变化。
    QObject::connect(m_playerCore, &PlayerCore::mediaTitleChanged, this, &PlayerController::mediaTitleChanged);
    QObject::connect(m_playerCore, &PlayerCore::mediaSubtitleChanged, this, &PlayerController::mediaSubtitleChanged);
    QObject::connect(m_playerCore, &PlayerCore::mediaSourceChanged, this, &PlayerController::mediaSourceChanged);
    QObject::connect(m_playerCore, &PlayerCore::playingChanged, this, &PlayerController::playingChanged);
    QObject::connect(m_playerCore, &PlayerCore::mutedChanged, this, &PlayerController::mutedChanged);
    QObject::connect(m_playerCore, &PlayerCore::volumeChanged, this, &PlayerController::volumeChanged);
    QObject::connect(m_playerCore, &PlayerCore::playbackSpeedChanged, this, &PlayerController::playbackSpeedChanged);
    QObject::connect(m_playerCore, &PlayerCore::positionMsChanged, this, &PlayerController::positionMsChanged);
    QObject::connect(m_playerCore, &PlayerCore::durationMsChanged, this, &PlayerController::durationMsChanged);
    QObject::connect(m_playerCore, &PlayerCore::videoFrameTokenChanged, this, &PlayerController::videoFrameTokenChanged);
    QObject::connect(m_playerCore, &PlayerCore::stateChanged, this, &PlayerController::stateChanged);
    QObject::connect(m_playerCore, &PlayerCore::statusTextChanged, this, &PlayerController::statusTextChanged);
    QObject::connect(m_playlistModel, &PlaylistModel::currentIndexChanged, this, &PlayerController::playlistCurrentIndexChanged);
}

PlayerController::~PlayerController() = default;

QObject *PlayerController::playlistModel() const
{
    return m_playlistModel;
}

QString PlayerController::mediaTitle() const
{
    return m_playerCore->mediaTitle();
}

QString PlayerController::mediaSubtitle() const
{
    return m_playerCore->mediaSubtitle();
}

QUrl PlayerController::mediaSource() const
{
    return m_playerCore->mediaSource();
}

QString PlayerController::mediaSourceDisplay() const
{
    return m_playerCore->mediaSourceDisplay();
}

QString PlayerController::stateLabel() const
{
    return m_playerCore->stateLabel();
}

QString PlayerController::statusText() const
{
    return m_playerCore->statusText();
}

bool PlayerController::playing() const
{
    return m_playerCore->playing();
}

bool PlayerController::muted() const
{
    return m_playerCore->muted();
}

float PlayerController::volume() const
{
    return m_playerCore->volume();
}

float PlayerController::playbackSpeed() const
{
    return m_playerCore->playbackSpeed();
}

qint64 PlayerController::positionMs() const
{
    return m_playerCore->positionMs();
}

qint64 PlayerController::durationMs() const
{
    return m_playerCore->durationMs();
}

qint64 PlayerController::videoFrameToken() const
{
    return m_playerCore->videoFrameToken();
}

PlayerTypes::PlayerState PlayerController::state() const
{
    return m_playerCore->state();
}

void PlayerController::setVideoFrameProvider(VideoFrameProvider *videoFrameProvider)
{
    m_playerCore->setVideoFrameProvider(videoFrameProvider);
}

void PlayerController::openFileUrl(const QUrl &url)
{
    if (!m_playlistModel || !url.isValid() || url.isEmpty()) {
        return;
    }

    // 打开媒体前先把它同步进播放列表，并尽量复用已有条目，避免重复追加同一路径。
    const int existingIndex = m_playlistModel->indexOfUrl(url);
    const int playlistIndex = existingIndex >= 0 ? existingIndex : m_playlistModel->appendUrl(url);
    if (playlistIndex >= 0) {
        m_playlistModel->setCurrentIndex(playlistIndex);
    }

    m_playerCore->openFileUrl(url);
}

void PlayerController::play()
{
    m_playerCore->play();
}

void PlayerController::pause()
{
    m_playerCore->pause();
}

void PlayerController::stop()
{
    m_playerCore->stop();
}

void PlayerController::seek(qint64 positionMs)
{
    m_playerCore->seek(positionMs);
}

void PlayerController::setVolume(float volume)
{
    m_playerCore->setVolume(volume);
}

void PlayerController::setMuted(bool muted)
{
    m_playerCore->setMuted(muted);
}

void PlayerController::setPlaybackSpeed(float playbackSpeed)
{
    m_playerCore->setPlaybackSpeed(playbackSpeed);
}

int PlayerController::appendPlaylistUrl(const QUrl &url, qint64 durationMs)
{
    if (!m_playlistModel || !url.isValid() || url.isEmpty()) {
        return -1;
    }

    const int index = m_playlistModel->appendUrl(url, durationMs);
    if (index >= 0) {
        m_playlistModel->setCurrentIndex(index);
    }
    return index;
}

void PlayerController::activatePlaylistIndex(int index)
{
    if (!m_playlistModel || index < 0 || index >= m_playlistModel->count()) {
        return;
    }

    // 切歌时先更新列表选中项，再走 openFileUrl 触发新的会话准备，
    // 最后把当前的速度、音量和静音状态重新施加到新会话上，保持 UI 体验连续。
    m_playlistModel->setCurrentIndex(index);
    const PlaylistItem item = m_playlistModel->itemAt(index);
    openFileUrl(item.url);
    setPlaybackSpeed(playbackSpeed());
    setVolume(volume());
    setMuted(muted());
}

void PlayerController::activateRelativePlaylist(int offset)
{
    if (!m_playlistModel || m_playlistModel->count() <= 0) {
        return;
    }

    // 通过取模实现循环切换：上一首/下一首在列表首尾都不会越界。
    const int currentIndex = m_playlistModel->currentIndex();
    const int nextIndex = currentIndex < 0 ? 0 : (currentIndex + offset + m_playlistModel->count()) % m_playlistModel->count();
    activatePlaylistIndex(nextIndex);
}

bool PlayerController::removePlaylistIndex(int index)
{
    if (!m_playlistModel) {
        return false;
    }

    // 删除当前曲目时，需要在模型完成索引重排后决定是否自动切到新的 currentIndex。
    const bool removingCurrent = index == m_playlistModel->currentIndex();
    const bool removed = m_playlistModel->removeAt(index);
    if (!removed) {
        return false;
    }

    if (m_playlistModel->count() <= 0) {
        // 列表清空后，播放器也必须同步回到“无媒体”状态，避免 UI 还保留旧信息。
        m_playerCore->clearMedia();
        return true;
    }

    if (removingCurrent) {
        const int newCurrentIndex = m_playlistModel->currentIndex();
        if (newCurrentIndex >= 0) {
            const PlaylistItem item = m_playlistModel->itemAt(newCurrentIndex);
            // 这里重新打开新的当前项，让播放核心与列表选择保持一致。
            openFileUrl(item.url);
        }
    }

    return true;
}

void PlayerController::clearPlaylist()
{
    if (!m_playlistModel) {
        return;
    }

    m_playlistModel->clear();
    m_playerCore->clearMedia();
}
