#pragma once

#include <QObject>

class PacketQueue;
class FrameQueue;
struct PlaybackSession;
struct AVCodecContext;
struct AVFrame;
struct AVStream;

class DecodeWorker : public QObject
{
    Q_OBJECT

public:
    enum class StreamType {
        Audio,
        Video
    };

    explicit DecodeWorker(PlaybackSession *session, StreamType streamType);

    void run();
    bool reachedEnd() const;

private:
    bool isAudio() const;
    AVCodecContext *codecContext() const;
    AVStream *stream() const;
    PacketQueue *packetQueue() const;
    FrameQueue *frameQueue() const;
    bool receiveDecodedFrames(bool draining, bool *decoderExhausted = nullptr);
    bool drainDecoder();
    bool handleDecodedFrame(const AVFrame *frame);

    PlaybackSession *m_session = nullptr;
    StreamType m_streamType = StreamType::Video;
    AVFrame *m_decodeFrame = nullptr;
    quint64 m_observedSeekSerial = 0;
    bool m_reachedEnd = false;
};
