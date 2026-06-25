#pragma once

#include <QMutex>
#include <QQueue>
#include <QWaitCondition>
#include <QMutexLocker>

struct AVFrame;

class FrameQueue
{
public:
    enum class PopResult {
        Frame,
        Flush,
        Finished
    };

    explicit FrameQueue(int maxFrames = 24);
    ~FrameQueue();

    bool push(AVFrame *frame);
    void pushFlush();
    PopResult pop(AVFrame **frame);
    void clear();
    void setFinished();
    void resetForSeek();
    void abort();

private:
    struct Item
    {
        AVFrame *frame = nullptr;
        bool flush = false;
    };

    void clearLocked();

    QMutex m_mutex;
    QWaitCondition m_notEmpty;
    QWaitCondition m_notFull;
    QQueue<Item> m_items;
    int m_maxFrames = 24;
    bool m_finished = false;
    bool m_abortRequested = false;
};
