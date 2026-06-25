#include "decodeworker.h"

#include "ffmpegutils.h"
#include "framequeue.h"
#include "packetqueue.h"
#include "playbacksession.h"

#include <QDebug>
#include <QThread>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/frame.h>
}

DecodeWorker::DecodeWorker(PlaybackSession *session, StreamType streamType)
    : QObject(nullptr)
    , m_session(session)
    , m_streamType(streamType)
{
}

void DecodeWorker::run()
{
    if (!m_session || !codecContext() || !stream() || !packetQueue() || !frameQueue()) {
        m_reachedEnd = false;
        return;
    }

    m_decodeFrame = av_frame_alloc();
    if (!m_decodeFrame) {
        m_reachedEnd = false;
        return;
    }

    bool reachedEnd = false;
    bool failed = false;
    m_observedSeekSerial = m_session->seekSerial.load();

    while (!m_session->stopRequested.load()) {
        if (m_session->pauseRequested.load()) {
            QThread::msleep(30);
            continue;
        }

        AVPacket *packet = nullptr;
        const PacketQueue::PopResult popResult = packetQueue()->pop(&packet);
        if (popResult == PacketQueue::PopResult::Finished) {
            reachedEnd = drainDecoder();
            break;
        }
        if (popResult == PacketQueue::PopResult::Flush) {
            avcodec_flush_buffers(codecContext());
            m_observedSeekSerial = m_session->seekSerial.load();
            frameQueue()->resetForSeek();
            frameQueue()->pushFlush();
            continue;
        }

        const int sendResult = avcodec_send_packet(codecContext(), packet);
        av_packet_free(&packet);
        if (sendResult < 0) {
            qWarning().noquote() << "FFmpeg send packet failed:" << ffmpegErrorString(sendResult);
            continue;
        }

        if (!receiveDecodedFrames(false)) {
            failed = true;
            break;
        }
    }

    if (frameQueue() && !m_session->stopRequested.load()) {
        frameQueue()->setFinished();
    }
    if (m_decodeFrame) {
        av_frame_free(&m_decodeFrame);
    }
    m_reachedEnd = reachedEnd && !failed && !m_session->stopRequested.load();
}

bool DecodeWorker::reachedEnd() const
{
    return m_reachedEnd;
}

bool DecodeWorker::isAudio() const
{
    return m_streamType == StreamType::Audio;
}

AVCodecContext *DecodeWorker::codecContext() const
{
    return isAudio() ? m_session->audioCodecContext : m_session->videoCodecContext;
}

AVStream *DecodeWorker::stream() const
{
    const int streamIndex = isAudio() ? m_session->audioStreamIndex : m_session->videoStreamIndex;
    if (streamIndex < 0 || !m_session->formatContext) {
        return nullptr;
    }
    return m_session->formatContext->streams[streamIndex];
}

PacketQueue *DecodeWorker::packetQueue() const
{
    return isAudio() ? m_session->audioPacketQueue : m_session->videoPacketQueue;
}

FrameQueue *DecodeWorker::frameQueue() const
{
    return isAudio() ? m_session->audioFrameQueue : m_session->videoFrameQueue;
}

bool DecodeWorker::receiveDecodedFrames(bool draining, bool *decoderExhausted)
{
    while (!m_session->stopRequested.load()) {
        const int receiveResult = avcodec_receive_frame(codecContext(), m_decodeFrame);
        if (receiveResult == AVERROR(EAGAIN)) {
            if (decoderExhausted) {
                *decoderExhausted = false;
            }
            return true;
        }
        if (receiveResult == AVERROR_EOF) {
            if (decoderExhausted) {
                *decoderExhausted = true;
            }
            return true;
        }
        if (receiveResult < 0) {
            qWarning().noquote() << "FFmpeg receive frame failed:" << ffmpegErrorString(receiveResult);
            return false;
        }

        const bool handled = handleDecodedFrame(m_decodeFrame);
        av_frame_unref(m_decodeFrame);
        if (!handled) {
            return draining || m_session->seekRequested.load() || m_session->seekSerial.load() != m_observedSeekSerial;
        }
    }

    return false;
}

bool DecodeWorker::drainDecoder()
{
    const int sendResult = avcodec_send_packet(codecContext(), nullptr);
    if (sendResult < 0 && sendResult != AVERROR_EOF) {
        qWarning().noquote() << "FFmpeg drain decoder failed:" << ffmpegErrorString(sendResult);
        return false;
    }

    bool decoderExhausted = false;
    while (!m_session->stopRequested.load()) {
        if (!receiveDecodedFrames(true, &decoderExhausted)) {
            return false;
        }
        if (decoderExhausted) {
            return true;
        }
    }

    return false;
}

bool DecodeWorker::handleDecodedFrame(const AVFrame *frame)
{
    if (!frameQueue() || !frame) {
        return false;
    }

    AVFrame *clonedFrame = av_frame_clone(frame);
    if (!clonedFrame) {
        qWarning().noquote() << "AVFrame clone failed when pushing to frame queue.";
        return false;
    }

    if (!frameQueue()->push(clonedFrame)) {
        return false;
    }

    return true;
}
