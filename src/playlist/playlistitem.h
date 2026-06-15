#pragma once

#include <QString>
#include <QUrl>

struct PlaylistItem
{
    QString title;
    QString source;
    QUrl url;
    qint64 durationMs = 0;
};
