#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

#include <list>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

class PlayerCore;
class VideoFrameProvider;
class PacketQueue;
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

    explicit DecodeWorker(PlayerCore *playerCore,
                          PlaybackSession *session,
                          VideoFrameProvider *videoFrameProvider,
                          StreamType streamType);

    void run();
    bool reachedEnd() const;

private:
    bool isAudio() const;
    AVCodecContext *codecContext() const;
    AVStream *stream() const;
    PacketQueue *packetQueue() const;
    bool receiveDecodedFrames(bool draining, bool *decoderExhausted = nullptr);
    bool drainDecoder();
    bool handleDecodedFrame(AVFrame *frame);
    void resetPlaybackClock();
    qint64 playbackElapsedMs();
    void updatePauseAccounting();
    bool waitForVideoPresentation(double ptsSeconds);
    void presentVideoFrame(const AVFrame *frame);
    bool playAudioFrame(AVFrame *frame, qint64 ptsMs);

#ifdef Q_OS_WIN
    struct PendingAudioBuffer
    {
        QByteArray data;
        WAVEHDR header = {};
        int sampleCount = 0;
        bool prepared = false;
    };

    int queuedAudioMs() const;
    void cleanupAudioBuffers(bool force);
#endif

    QPointer<PlayerCore> m_playerCore;
    PlaybackSession *m_session = nullptr;
    VideoFrameProvider *m_videoFrameProvider = nullptr;
    StreamType m_streamType = StreamType::Video;
    AVFrame *m_decodeFrame = nullptr;
    QByteArray m_audioBuffer;
    QElapsedTimer m_playbackClock;
    quint64 m_observedSeekSerial = 0;
    double m_playbackClockBasePtsSeconds = -1.0;
    qint64 m_accumulatedPausedMs = 0;
    qint64 m_pauseStartedElapsedMs = 0;
    bool m_pauseAccountingActive = false;
    double m_nextVideoPtsSeconds = 0.0;
    bool m_reachedEnd = false;

#ifdef Q_OS_WIN
    static constexpr int kMaxQueuedAudioMs = 240;
    std::list<PendingAudioBuffer> m_pendingAudioBuffers;
#endif
};