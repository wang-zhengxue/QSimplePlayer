#pragma once

#include <QMutex>
#include <QQueue>
#include <QWaitCondition>
#include <QMutexLocker>

struct AVPacket;

class PacketQueue
{
public:
    enum class PopResult {
        Packet,
        Flush,
        Finished
    };

    explicit PacketQueue(int maxPackets = 96);
    ~PacketQueue();

    bool push(AVPacket *packet);
    void pushFlush();
    PopResult pop(AVPacket **packet);
    void clear();
    void setFinished();
    void resetForSeek();
    void abort();

private:
    struct Item
    {
        AVPacket *packet = nullptr;
        bool flush = false;
    };

    void clearLocked();

    QMutex m_mutex;
    QWaitCondition m_notEmpty;
    QWaitCondition m_notFull;
    QQueue<Item> m_items;
    int m_maxPackets = 96;
    bool m_finished = false;
    bool m_abortRequested = false;
};