#include "playercontroller.h"

#include "playercore.h"

PlayerController::PlayerController(QObject *parent)
    : QObject(parent)
    , m_playerCore(new PlayerCore(this))
{
    QObject::connect(m_playerCore, &PlayerCore::mediaTitleChanged, this, &PlayerController::mediaTitleChanged);
    QObject::connect(m_playerCore, &PlayerCore::mediaSubtitleChanged, this, &PlayerController::mediaSubtitleChanged);
    QObject::connect(m_playerCore, &PlayerCore::mediaSourceChanged, this, &PlayerController::mediaSourceChanged);
    QObject::connect(m_playerCore, &PlayerCore::playingChanged, this, &PlayerController::playingChanged);
    QObject::connect(m_playerCore, &PlayerCore::mutedChanged, this, &PlayerController::mutedChanged);
    QObject::connect(m_playerCore, &PlayerCore::volumeChanged, this, &PlayerController::volumeChanged);
    QObject::connect(m_playerCore, &PlayerCore::playbackSpeedChanged, this, &PlayerController::playbackSpeedChanged);
    QObject::connect(m_playerCore, &PlayerCore::positionMsChanged, this, &PlayerController::positionMsChanged);
    QObject::connect(m_playerCore, &PlayerCore::durationMsChanged, this, &PlayerController::durationMsChanged);
    QObject::connect(m_playerCore, &PlayerCore::stateChanged, this, &PlayerController::stateChanged);
    QObject::connect(m_playerCore, &PlayerCore::statusTextChanged, this, &PlayerController::statusTextChanged);
}

PlayerController::~PlayerController() = default;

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

PlayerTypes::PlayerState PlayerController::state() const
{
    return m_playerCore->state();
}

void PlayerController::openFile()
{
    emit fileOpenRequested();
}

void PlayerController::openFileUrl(const QUrl &url)
{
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
