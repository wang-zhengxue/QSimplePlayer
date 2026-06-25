#pragma once

#include <QObject>

struct PlaybackSession;

class DemuxWorker : public QObject
{
    Q_OBJECT

public:
    explicit DemuxWorker(PlaybackSession *session);

    void run();
    bool reachedEnd() const;

private:
    void applySeek(qint64 positionMs);

    PlaybackSession *m_session = nullptr;
    bool m_reachedEnd = false;
};