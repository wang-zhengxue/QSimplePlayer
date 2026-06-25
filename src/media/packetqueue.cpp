#include "packetqueue.h"

extern "C" {
#include <libavcodec/avcodec.h>
}

PacketQueue::PacketQueue(int maxPackets)
    : m_maxPackets(maxPackets)
{
}

PacketQueue::~PacketQueue()
{
    abort();
    clear();
}

bool PacketQueue::push(AVPacket *packet)
{
    if (!packet) {
        return true;
    }

    QMutexLocker locker(&m_mutex);
    while (!m_abortRequested && m_items.size() >= m_maxPackets) {
        m_notFull.wait(&m_mutex, 20);
    }

    if (m_abortRequested) {
        av_packet_free(&packet);
        return false;
    }

    m_items.enqueue(Item{packet, false});
    m_notEmpty.wakeOne();
    return true;
}

void PacketQueue::pushFlush()
{
    QMutexLocker locker(&m_mutex);
    m_items.enqueue(Item{nullptr, true});
    m_finished = false;
    m_notEmpty.wakeAll();
}

PacketQueue::PopResult PacketQueue::pop(AVPacket **packet)
{
    if (packet) {
        *packet = nullptr;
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

    if (packet) {
        *packet = item.packet;
    } else {
        av_packet_free(&item.packet);
    }
    return PopResult::Packet;
}

void PacketQueue::clear()
{
    QMutexLocker locker(&m_mutex);
    clearLocked();
    m_notFull.wakeAll();
}

void PacketQueue::setFinished()
{
    QMutexLocker locker(&m_mutex);
    m_finished = true;
    m_notEmpty.wakeAll();
}

void PacketQueue::resetForSeek()
{
    QMutexLocker locker(&m_mutex);
    clearLocked();
    m_finished = false;
    m_notFull.wakeAll();
    m_notEmpty.wakeAll();
}

void PacketQueue::abort()
{
    QMutexLocker locker(&m_mutex);
    m_abortRequested = true;
    m_notEmpty.wakeAll();
    m_notFull.wakeAll();
}

void PacketQueue::clearLocked()
{
    while (!m_items.isEmpty()) {
        Item item = m_items.dequeue();
        if (item.packet) {
            av_packet_free(&item.packet);
        }
    }
}