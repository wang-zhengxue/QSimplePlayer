#include "demuxworker.h"

#include "ffmpegutils.h"
#include "packetqueue.h"
#include "playbacksession.h"

#include <QDebug>
#include <QThread>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

namespace
{
constexpr bool kDecodeAudioForTest = true;
}

DemuxWorker::DemuxWorker(PlaybackSession *session)
    : m_session(session)
{
}

void DemuxWorker::run()
{
    if (!m_session || !m_session->formatContext) {
        m_reachedEnd = false;
        return;
    }

    bool reachedEnd = false;
    while (!m_session->stopRequested.load()) {
        if (m_session->seekRequested.exchange(false)) {
            applySeek(m_session->pendingSeekMs.load());
        }

        if (m_session->pauseRequested.load()) {
            QThread::msleep(30);
            continue;
        }

        AVPacket *packet = av_packet_alloc();
        if (!packet) {
            qWarning().noquote() << "FFmpeg packet allocation failed.";
            break;
        }

        const int readResult = av_read_frame(m_session->formatContext, packet);
        if (readResult == AVERROR_EOF) {
            av_packet_free(&packet);
            reachedEnd = true;
            break;
        }
        if (readResult < 0) {
            qWarning().noquote() << "FFmpeg read frame failed:" << ffmpegErrorString(readResult);
            av_packet_free(&packet);
            break;
        }

        PacketQueue *targetQueue = nullptr;
        if (packet->stream_index == m_session->videoStreamIndex) {
            targetQueue = m_session->videoPacketQueue;
        } else if (packet->stream_index == m_session->audioStreamIndex && kDecodeAudioForTest) {
            targetQueue = m_session->audioPacketQueue;
        }

        if (!targetQueue) {
            av_packet_free(&packet);
            continue;
        }
        if (!targetQueue->push(packet) && m_session->stopRequested.load()) {
            break;
        }
    }

    if (m_session->audioPacketQueue) {
        m_session->audioPacketQueue->setFinished();
    }
    if (m_session->videoPacketQueue) {
        m_session->videoPacketQueue->setFinished();
    }
    m_reachedEnd = reachedEnd && !m_session->stopRequested.load();
}

bool DemuxWorker::reachedEnd() const
{
    return m_reachedEnd;
}

void DemuxWorker::applySeek(qint64 positionMs)
{
    if (!m_session || !m_session->formatContext) {
        return;
    }

    // seek 只能由 demux 线程操作 AVFormatContext；解码器 flush 通过队列标记交给各自解码线程完成。
    const int64_t seekTarget = positionMs * (AV_TIME_BASE / 1000);
    const int seekResult = av_seek_frame(m_session->formatContext, -1, seekTarget, AVSEEK_FLAG_BACKWARD);
    if (seekResult < 0) {
        qWarning().noquote() << "FFmpeg seek failed:" << ffmpegErrorString(seekResult);
    }

    if (m_session->audioPacketQueue) {
        m_session->audioPacketQueue->resetForSeek();
        m_session->audioPacketQueue->pushFlush();
    }
    if (m_session->videoPacketQueue) {
        m_session->videoPacketQueue->resetForSeek();
        m_session->videoPacketQueue->pushFlush();
    }
}