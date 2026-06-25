#include "framequeue.h"

extern "C" {
#include <libavutil/frame.h>
}

FrameQueue::FrameQueue(int maxFrames)
    : m_maxFrames(maxFrames)
{
}

FrameQueue::~FrameQueue()
{
    abort();
    clear();
}

bool FrameQueue::push(AVFrame *frame)
{
    if (!frame) {
        return true;
    }

    QMutexLocker locker(&m_mutex);
    while (!m_abortRequested && m_items.size() >= m_maxFrames) {
        m_notFull.wait(&m_mutex, 20);
    }

    if (m_abortRequested) {
        av_frame_free(&frame);
        return false;
    }

    m_items.enqueue(Item{frame, false});
    m_notEmpty.wakeOne();
    return true;
}

void FrameQueue::pushFlush()
{
    QMutexLocker locker(&m_mutex);
    m_items.enqueue(Item{nullptr, true});
    m_finished = false;
    m_notEmpty.wakeAll();
}

FrameQueue::PopResult FrameQueue::pop(AVFrame **frame)
{
    if (frame) {
        *frame = nullptr;
    }

    QMutexLocker locker(&m_mutex);
    while (!m_abortRequested && m_items.isEmpty() && !m_finished) {
        m_notEmpty.wait(&m_mutex, 20);
    }

    if (m_abortRequested || (m_items.isEmpty() && m_finished)) {
        return PopResult::Finished;
    }

    Item item = m_items.dequeue();
    m_notFull.wakeOne();
    if (item.flush) {
        return PopResult::Flush;
    }

    if (frame) {
        *frame = item.frame;
    } else {
        av_frame_free(&item.frame);
    }
    return PopResult::Frame;
}

void FrameQueue::clear()
{
    QMutexLocker locker(&m_mutex);
    clearLocked();
    m_notFull.wakeAll();
}

void FrameQueue::setFinished()
{
    QMutexLocker locker(&m_mutex);
    m_finished = true;
    m_notEmpty.wakeAll();
}

void FrameQueue::resetForSeek()
{
    QMutexLocker locker(&m_mutex);
    clearLocked();
    m_finished = false;
    m_notFull.wakeAll();
    m_notEmpty.wakeAll();
}

void FrameQueue::abort()
{
    QMutexLocker locker(&m_mutex);
    m_abortRequested = true;
    m_notEmpty.wakeAll();
    m_notFull.wakeAll();
}

void FrameQueue::clearLocked()
{
    while (!m_items.isEmpty()) {
        Item item = m_items.dequeue();
        if (item.frame) {
            av_frame_free(&item.frame);
        }
    }
}
