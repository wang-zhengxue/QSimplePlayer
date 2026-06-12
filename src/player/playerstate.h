#pragma once

#include <QObject>

namespace PlayerTypes
{
Q_NAMESPACE

enum class PlayerState {
    Idle,
    Opening,
    Playing,
    Paused,
    Stopped,
    Buffering,
    Ended,
    Error
};
Q_ENUM_NS(PlayerState)
}

Q_DECLARE_METATYPE(PlayerTypes::PlayerState)
